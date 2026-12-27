import AppKit
@preconcurrency import AVFoundation
import Core

/// Asks for cameras and microphones only when the user turns one on.
enum CaptureAccess {
    enum Answer { case granted, denied, unavailable }
    static func request(_ type: AVMediaType) async -> Answer {
        switch AVCaptureDevice.authorizationStatus(for: type) {
        case .authorized: return .granted
        case .denied, .restricted: return .denied
        default:
            // Without a usage text macOS ends the app instead of asking.
            guard Bundle.main.object(forInfoDictionaryKey: type == .video ? "NSCameraUsageDescription" : "NSMicrophoneUsageDescription") != nil else { return .unavailable }
            return await AVCaptureDevice.requestAccess(for: type) ? .granted : .denied
        }
    }
}

/// A running input whose picture every output shares.
@MainActor final class InputSession: ObservableObject {
    enum Phase: Equatable { case starting, running, failed(String) }
    static let patternID = "amvon.test-pattern"
    let feed: SurfaceFeed
    private(set) var item: MediaItem
    @Published private(set) var phase = Phase.starting
    private let bus: AudioBus, silent: Bool
    private let session = AVCaptureSession(), queue = DispatchQueue(label: "amvon.input", qos: .userInitiated)
    private var receiver: InputReceiver?, monitor: AVCaptureAudioPreviewOutput?, pattern: PatternSource?, watch: [NSObjectProtocol] = []
    private var stopped = false
    private var level = 1.0
    var device: String? { didSet { monitor?.outputDeviceUniqueID = device } }

    init(_ i: MediaItem, bus: AudioBus, silent: Bool) { item = i; feed = SurfaceFeed(i); self.bus = bus; self.silent = silent }
    func update(_ i: MediaItem) {
        let audio = item.settings.audioDevice != i.settings.audioDevice
        item = i; feed.update(i); setLevel(level)
        if audio, phase == .running, pattern == nil { Task { await connectAudio() } }
    }
    func setLevel(_ l: Double) { level = l; monitor?.volume = silent ? 0 : Float(item.volume * l); receiver?.setGain(item.volume * l) }

    func start() async {
        // The browser brings its own pictures.
        if item.path == Browser.path { phase = .running; return }
        if item.path == Self.patternID {
            let p = PatternSource { [weak self] b in DispatchQueue.main.async { MainActor.assumeIsolated { self?.feed.push(.buffer(b)) } } }
            pattern = p; p.start(); phase = .running; return
        }
        guard let camera = AVCaptureDevice(uniqueID: item.path) else { phase = .failed("“\(item.name)” is not connected."); return }
        switch await CaptureAccess.request(.video) {
        case .denied: phase = .failed("Amvon may not use the camera. Allow it in System Settings, Privacy & Security, Camera."); return
        case .unavailable: phase = .failed("This build cannot ask for the camera. Use the packaged app."); return
        case .granted: break
        }
        guard !stopped else { return }
        do {
            let input = try AVCaptureDeviceInput(device: camera)
            let r = InputReceiver(bus: bus) { [weak self] b in DispatchQueue.main.async { MainActor.assumeIsolated { self?.feed.push(.buffer(b)) } } }
            let out = AVCaptureVideoDataOutput()
            out.videoSettings = [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA, kCVPixelBufferIOSurfacePropertiesKey as String: [:] as [String: Any], kCVPixelBufferMetalCompatibilityKey as String: true]
            out.alwaysDiscardsLateVideoFrames = true
            out.setSampleBufferDelegate(r, queue: queue)
            session.beginConfiguration()
            guard session.canAddInput(input), session.canAddOutput(out) else { session.commitConfiguration(); phase = .failed("“\(item.name)” is in use or cannot be read."); return }
            session.addInput(input); session.addOutput(out); session.commitConfiguration()
            receiver = r; r.clock = session.synchronizationClock
        } catch { phase = .failed("“\(item.name)” could not be opened: \(error.localizedDescription)"); return }
        let c = NotificationCenter.default
        watch.append(c.addObserver(forName: AVCaptureDevice.wasDisconnectedNotification, object: nil, queue: .main) { [weak self] n in
            let id = (n.object as? AVCaptureDevice)?.uniqueID
            MainActor.assumeIsolated { if let self, id == self.item.path { self.phase = .failed("“\(self.item.name)” was disconnected.") } }
        })
        watch.append(c.addObserver(forName: AVCaptureDevice.wasConnectedNotification, object: nil, queue: .main) { [weak self] n in
            let id = (n.object as? AVCaptureDevice)?.uniqueID
            MainActor.assumeIsolated { if let self, id == self.item.path { self.reconnect() } }
        })
        await connectAudio()
        nonisolated(unsafe) let s = session
        queue.async { s.startRunning() }
        phase = .running
    }
    private func reconnect() {
        guard !stopped, let camera = AVCaptureDevice(uniqueID: item.path), let input = try? AVCaptureDeviceInput(device: camera) else { return }
        session.beginConfiguration()
        session.inputs.filter { ($0 as? AVCaptureDeviceInput)?.device.uniqueID == item.path }.forEach(session.removeInput)
        if session.canAddInput(input) { session.addInput(input) }
        session.commitConfiguration()
        nonisolated(unsafe) let s = session
        queue.async { if !s.isRunning { s.startRunning() } }
        phase = .running
    }
    private func connectAudio() async {
        session.inputs.filter { ($0 as? AVCaptureDeviceInput)?.device.hasMediaType(.audio) == true && ($0 as? AVCaptureDeviceInput)?.device.uniqueID != item.path }.forEach(session.removeInput)
        session.outputs.filter { $0 is AVCaptureAudioDataOutput || $0 is AVCaptureAudioPreviewOutput }.forEach(session.removeOutput)
        monitor = nil
        guard let id = item.settings.audioDevice, let mic = AVCaptureDevice(uniqueID: id), await CaptureAccess.request(.audio) == .granted, !stopped, let input = try? AVCaptureDeviceInput(device: mic) else { return }
        let data = AVCaptureAudioDataOutput(), play = AVCaptureAudioPreviewOutput()
        data.audioSettings = [AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: AudioBus.rate, AVNumberOfChannelsKey: 2, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true, AVLinearPCMIsNonInterleaved: false, AVLinearPCMIsBigEndianKey: false]
        session.beginConfiguration()
        if session.canAddInput(input) { session.addInput(input) }
        if session.canAddOutput(data) { data.setSampleBufferDelegate(receiver, queue: queue); session.addOutput(data) }
        if session.canAddOutput(play) { session.addOutput(play); play.outputDeviceUniqueID = device; monitor = play }
        session.commitConfiguration()
        setLevel(level)
    }
    func stop() {
        stopped = true; pattern?.stop(); pattern = nil
        watch.forEach(NotificationCenter.default.removeObserver); watch = []
        nonisolated(unsafe) let s = session
        queue.async { if s.isRunning { s.stopRunning() } }
    }
}

final class InputReceiver: NSObject, AVCaptureVideoDataOutputSampleBufferDelegate, AVCaptureAudioDataOutputSampleBufferDelegate, @unchecked Sendable {
    private let onFrame: (CVPixelBuffer) -> Void, bus: AudioBus, source: BusSource
    private let lock = NSLock()
    private var gain: Float = 1
    var clock: CMClock?
    init(bus: AudioBus, onFrame: @escaping (CVPixelBuffer) -> Void) { self.bus = bus; source = BusSource(bus); self.onFrame = onFrame }
    func setGain(_ g: Double) { lock.withLock { gain = Float(g) } }
    func captureOutput(_ o: AVCaptureOutput, didOutput s: CMSampleBuffer, from c: AVCaptureConnection) {
        if let b = CMSampleBufferGetImageBuffer(s) { onFrame(b); return }
        guard bus.isActive, let f = s.formatDescription.map(AVAudioFormat.init(cmAudioFormatDescription:)), let b = AVAudioPCMBuffer(pcmFormat: f, frameCapacity: AVAudioFrameCount(s.numSamples)) else { return }
        b.frameLength = AVAudioFrameCount(s.numSamples)
        guard CMSampleBufferCopyPCMDataIntoAudioBufferList(s, at: 0, frameCount: Int32(s.numSamples), into: b.mutableAudioBufferList) == noErr else { return }
        let time = clock.map { CMSyncConvertTime(s.presentationTimeStamp, from: $0, to: CMClockGetHostTimeClock()) } ?? s.presentationTimeStamp
        let g = lock.withLock { gain }
        bus.queue.async { [self] in source.write(b, host: time.seconds, gain: g) }
    }
}

/// A moving test picture drawn here, for checking outputs without a camera.
final class PatternSource: @unchecked Sendable {
    private let onFrame: (CVPixelBuffer) -> Void
    private let queue = DispatchQueue(label: "amvon.pattern")
    private var timer: DispatchSourceTimer?, pool: CVPixelBufferPool?
    private var base: CGImage?
    static let size = CGSize(width: 1280, height: 720)
    init(_ f: @escaping (CVPixelBuffer) -> Void) { onFrame = f }
    func start() {
        let s = Self.size
        CVPixelBufferPoolCreate(nil, nil, [kCVPixelBufferPixelFormatTypeKey: kCVPixelFormatType_32BGRA, kCVPixelBufferWidthKey: Int(s.width), kCVPixelBufferHeightKey: Int(s.height), kCVPixelBufferIOSurfacePropertiesKey: [:] as [String: Any], kCVPixelBufferMetalCompatibilityKey: true] as CFDictionary, &pool)
        let t = DispatchSource.makeTimerSource(queue: queue); t.schedule(deadline: .now(), repeating: 1.0 / 30, leeway: .milliseconds(3))
        t.setEventHandler { [weak self] in self?.draw() }
        timer = t; t.resume()
    }
    func stop() { timer?.cancel(); timer = nil }
    private func draw() {
        var b: CVPixelBuffer?
        guard let pool, CVPixelBufferPoolCreatePixelBuffer(nil, pool, &b) == kCVReturnSuccess, let b else { return }
        CVPixelBufferLockBaseAddress(b, []); defer { CVPixelBufferUnlockBaseAddress(b, []); onFrame(b) }
        guard let c = CGContext(data: CVPixelBufferGetBaseAddress(b), width: CVPixelBufferGetWidth(b), height: CVPixelBufferGetHeight(b), bitsPerComponent: 8, bytesPerRow: CVPixelBufferGetBytesPerRow(b),
                                space: PictureRenderer.sRGB, bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue) else { return }
        CVBufferSetAttachment(b, kCVImageBufferCGColorSpaceKey, PictureRenderer.sRGB, .shouldPropagate)
        let s = Self.size
        if base == nil { base = Self.background() }
        if let base { c.draw(base, in: CGRect(origin: .zero, size: s)) }
        let t = CACurrentMediaTime()
        c.setFillColor(CGColor(gray: 1, alpha: 0.9)); c.fill(CGRect(x: t.truncatingRemainder(dividingBy: 4) / 4 * (s.width - 8), y: 0, width: 8, height: s.height))
        c.setStrokeColor(CGColor(gray: 1, alpha: 0.9)); c.setLineWidth(6)
        let a = -t.truncatingRemainder(dividingBy: 1) * 2 * .pi + .pi / 2, m = CGPoint(x: s.width / 2, y: s.height / 2)
        c.strokeEllipse(in: CGRect(x: m.x - 90, y: m.y - 90, width: 180, height: 180)); c.move(to: m); c.addLine(to: CGPoint(x: m.x + cos(a) * 80, y: m.y + sin(a) * 80)); c.strokePath()
    }
    private static func background() -> CGImage? {
        let w = Int(size.width), h = Int(size.height)
        guard let c = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0, space: PictureRenderer.sRGB, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        let bars: [(Double, Double, Double)] = [(0.75, 0.75, 0.75), (0.75, 0.75, 0), (0, 0.75, 0.75), (0, 0.75, 0), (0.75, 0, 0.75), (0.75, 0, 0), (0, 0, 0.75)]
        for (i, b) in bars.enumerated() { c.setFillColor(CGColor(srgbRed: b.0, green: b.1, blue: b.2, alpha: 1)); c.fill(CGRect(x: Double(i) * size.width / 7, y: 150, width: size.width / 7 + 1, height: size.height - 150)) }
        for i in 0..<16 { c.setFillColor(CGColor(gray: Double(i) / 15, alpha: 1)); c.fill(CGRect(x: Double(i) * size.width / 16, y: 0, width: size.width / 16 + 1, height: 150)) }
        c.setStrokeColor(CGColor(gray: 1, alpha: 0.5)); c.setLineWidth(2); c.stroke(CGRect(x: size.width * 0.05, y: size.height * 0.05, width: size.width * 0.9, height: size.height * 0.9))
        return c.makeImage()
    }
}

/// Cameras and capture devices this Mac can see. Listing them needs no permission.
@MainActor final class CaptureDevices: ObservableObject {
    struct Device: Identifiable, Hashable { let id: String; let name: String }
    @Published private(set) var video: [Device] = []
    @Published private(set) var audio: [Device] = []
    private var watch: [NSObjectProtocol] = []
    init() {
        for n in [AVCaptureDevice.wasConnectedNotification, AVCaptureDevice.wasDisconnectedNotification] {
            watch.append(NotificationCenter.default.addObserver(forName: n, object: nil, queue: .main) { [weak self] _ in MainActor.assumeIsolated { self?.reload() } })
        }
    }
    func reload() {
        func list(_ kinds: [AVCaptureDevice.DeviceType], _ m: AVMediaType) -> [Device] {
            AVCaptureDevice.DiscoverySession(deviceTypes: kinds, mediaType: m, position: .unspecified).devices.map { Device(id: $0.uniqueID, name: $0.localizedName) }
        }
        video = list([.builtInWideAngleCamera, .external, .deskViewCamera] + (Bundle.main.object(forInfoDictionaryKey: "NSCameraUseContinuityCameraDeviceType") == nil ? [] : [.continuityCamera]), .video)
        audio = list([.microphone, .external], .audio)
    }
    func isConnected(_ item: MediaItem) -> Bool { item.path == InputSession.patternID || video.contains { $0.id == item.path } }
}
