import AVFoundation
import Combine
import Core

struct TimecodeSettings: Codable, Equatable, Sendable {
    enum Source: String, Codable, CaseIterable, Sendable { case file, input, midi
        var title: String { switch self { case .file: "Audio file"; case .input: "Audio input"; case .midi: "MIDI timecode" } }
    }
    var source = Source.file, file: String?, device: String?, channel = 0, rate: Timecode.Rate?
    /// Whether the timeline that asks for it follows incoming time.
    var isFollowed = true
}

/// Reads timecode from one source at a time and tells where it is now.
@MainActor final class TimecodeService: ObservableObject {
    enum State: Equatable { case off, waiting, locked, problem(String) }
    @Published private(set) var state = State.off
    @Published private(set) var current: Timecode?
    /// Where the file is being read, 0…1.
    @Published private(set) var progress = 0.0
    @Published var settings = TimecodeSettings() { didSet { if settings.source != oldValue.source || settings.file != oldValue.file || settings.device != oldValue.device || settings.channel != oldValue.channel || settings.rate != oldValue.rate { if isOn { stop(); start() } } } }
    var isOn: Bool { state != .off }
    /// New time, in seconds since midnight, and whether it is running. Nil when the signal is gone.
    var changed: ((Double?) -> Void)?
    private let live: LiveState
    private var timer: Timer?, lastFrame = Date.distantPast, lastShown = Date.distantPast
    private var file: AVAudioFile?, fileStart = Date(), decoder: LTCDecoder?, mtc = MTCDecoder(), capture: AudioCapture?
    static let patience = 0.5

    init(_ live: LiveState) { self.live = live }

    static func inputs() -> [(id: String, name: String)] {
        AVCaptureDevice.DiscoverySession(deviceTypes: [.microphone, .external], mediaType: .audio, position: .unspecified).devices.map { ($0.uniqueID, $0.localizedName) }
    }
    func start() {
        stop(); state = .waiting
        switch settings.source {
        case .midi: break
        case .file:
            guard let path = settings.file else { state = .problem("Choose a file with timecode."); return }
            do {
                let f = try AVAudioFile(forReading: URL(fileURLWithPath: path), commonFormat: .pcmFormatFloat32, interleaved: false)
                file = f; fileStart = Date(); decoder = LTCDecoder(sampleRate: f.processingFormat.sampleRate, rate: settings.rate)
            } catch { state = .problem("This file cannot be read as audio."); return }
        case .input:
            guard Bundle.main.object(forInfoDictionaryKey: "NSMicrophoneUsageDescription") != nil else { state = .problem("This build has no permission text for audio input, so macOS would not allow it."); return }
            // The only place that asks, and only because the user pressed Start.
            AVCaptureDevice.requestAccess(for: .audio) { ok in DispatchQueue.main.async { MainActor.assumeIsolated { [weak self] in
                guard let self, self.isOn, self.settings.source == .input else { return }
                if ok { self.listen() } else { self.state = .problem("Audio input is not allowed. Turn it on for Amvon in System Settings, Privacy & Security, Microphone.") }
            } } }
        }
        timer = Timer(timeInterval: 1 / 50, repeats: true) { [weak self] _ in MainActor.assumeIsolated { self?.tick() } }
        RunLoop.main.add(timer!, forMode: .common)
    }
    func stop() {
        timer?.invalidate(); timer = nil; file = nil; decoder = nil; capture?.stop(); capture = nil; mtc = MTCDecoder(); progress = 0
        if current != nil { changed?(nil) }
        current = nil; state = .off; if !live.timecode.isEmpty { live.timecode = "" }
    }
    private func listen() {
        guard let d = settings.device.flatMap(AVCaptureDevice.init(uniqueID:)) ?? AVCaptureDevice.default(for: .audio) else { state = .problem("The chosen input is not connected."); return }
        do {
            capture = try AudioCapture(d, channel: settings.channel, rate: settings.rate) { [weak self] f in DispatchQueue.main.async { MainActor.assumeIsolated { if let self, self.capture != nil { self.show(f) } } } }
        } catch { state = .problem("“\(d.localizedName)” could not be opened.") }
    }
    func midi(_ m: MIDIMessage) {
        guard isOn, settings.source == .midi, let r = mtc.read(m) else { return }
        show(r.timecode)
    }
    private func tick() {
        if let f = file { readFile(f) }
        if state == .locked, Date().timeIntervalSince(lastFrame) > Self.patience { state = .waiting; live.timecode = ""; current = nil; changed?(nil) }
    }
    /// Reads the file as fast as it would play, without making a sound.
    private func readFile(_ f: AVAudioFile) {
        let wanted = AVAudioFramePosition(Date().timeIntervalSince(fileStart) * f.processingFormat.sampleRate)
        guard f.framePosition < f.length else { stop(); return }
        let n = min(f.length, wanted) - f.framePosition
        guard n > 0, let b = AVAudioPCMBuffer(pcmFormat: f.processingFormat, frameCapacity: AVAudioFrameCount(n)), (try? f.read(into: b, frameCount: AVAudioFrameCount(n))) != nil, let data = b.floatChannelData else { return }
        let c = min(settings.channel, Int(f.processingFormat.channelCount) - 1)
        if let last = decoder?.read(UnsafeBufferPointer(start: data[c], count: Int(b.frameLength))).last { show(Timecode(count: last.timecode.count + 1, rate: last.timecode.rate)) }
        progress = Double(f.framePosition) / Double(max(1, f.length))
    }
    private func show(_ t: Timecode) {
        lastFrame = Date(); current = t; if state != .locked { state = .locked }
        // Every output and window watches LiveState, so it gets ten updates a second instead of thirty.
        if lastFrame.timeIntervalSince(lastShown) >= 0.095 { lastShown = lastFrame; live.timecode = t.text }
        changed?(t.time)
    }
}

/// Listens to one audio input and decodes timecode away from the main thread.
private final class AudioCapture: NSObject, AVCaptureAudioDataOutputSampleBufferDelegate, @unchecked Sendable {
    private let session = AVCaptureSession(), queue = DispatchQueue(label: "amvon.timecode", qos: .userInitiated), channel: Int, found: @Sendable (Timecode) -> Void
    private var decoder: LTCDecoder?, rate: Timecode.Rate?
    init(_ d: AVCaptureDevice, channel: Int, rate: Timecode.Rate?, found: @escaping @Sendable (Timecode) -> Void) throws {
        self.channel = channel; self.rate = rate; self.found = found
        super.init()
        let i = try AVCaptureDeviceInput(device: d), o = AVCaptureAudioDataOutput()
        guard session.canAddInput(i), session.canAddOutput(o) else { throw CocoaError(.featureUnsupported) }
        session.addInput(i); session.addOutput(o)
        o.audioSettings = [AVFormatIDKey: kAudioFormatLinearPCM, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true, AVLinearPCMIsNonInterleaved: false, AVLinearPCMIsBigEndianKey: false]
        o.setSampleBufferDelegate(self, queue: queue)
        queue.async { [session] in session.startRunning() }
    }
    func stop() { queue.async { [session] in session.stopRunning() } }
    func captureOutput(_ o: AVCaptureOutput, didOutput b: CMSampleBuffer, from c: AVCaptureConnection) {
        guard let f = CMSampleBufferGetFormatDescription(b)?.audioStreamBasicDescription, let block = CMSampleBufferGetDataBuffer(b), f.mChannelsPerFrame > 0 else { return }
        if decoder == nil { decoder = LTCDecoder(sampleRate: f.mSampleRate, rate: rate) }
        guard let data = try? block.dataBytes() else { return }
        let n = Int(f.mChannelsPerFrame), at = min(channel, n - 1)
        let samples = data.withUnsafeBytes { p in let v = p.bindMemory(to: Float.self); return stride(from: at, to: v.count, by: n).map { v[$0] } }
        if let last = decoder?.read(samples).last { found(Timecode(count: last.timecode.count + 1, rate: last.timecode.rate)) }
    }
}
