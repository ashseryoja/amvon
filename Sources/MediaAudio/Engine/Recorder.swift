import AppKit
@preconcurrency import AVFoundation
import Metal
import Core
import Render
import ProFormat

struct RecordingSettings: Codable, Equatable {
    enum Codec: String, Codable, CaseIterable { case h264, hevc, proRes }
    enum Container: String, Codable, CaseIterable { case mov, mp4 }
    /// Nil follows the first audience screen; `height` 0 keeps the screen's own size; `megabits` 0 picks a rate for the size.
    var screen: UUID?, height = 0, frameRate = 30, codec = Codec.h264, container = Container.mov, megabits = 0.0, folder: String?, includesAudio = true, audioKilobits = 192
    init() {}
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        screen = try c.decodeIfPresent(UUID.self, forKey: .screen); height = try c.decodeIfPresent(Int.self, forKey: .height) ?? height; frameRate = try c.decodeIfPresent(Int.self, forKey: .frameRate) ?? frameRate
        codec = try c.decodeIfPresent(Codec.self, forKey: .codec) ?? codec; container = try c.decodeIfPresent(Container.self, forKey: .container) ?? container; megabits = try c.decodeIfPresent(Double.self, forKey: .megabits) ?? megabits
        folder = try c.decodeIfPresent(String.self, forKey: .folder); includesAudio = try c.decodeIfPresent(Bool.self, forKey: .includesAudio) ?? includesAudio; audioKilobits = try c.decodeIfPresent(Int.self, forKey: .audioKilobits) ?? audioKilobits
    }
    var folderURL: URL { folder.map { URL(fileURLWithPath: $0) } ?? FileManager.default.urls(for: .moviesDirectory, in: .userDomainMask)[0].appendingPathComponent("Amvon") }
    /// ProRes only fits a QuickTime file.
    var fileContainer: Container { codec == .proRes ? .mov : container }
    func size(of s: ProSize) -> CGSize {
        let h = height > 0 ? Double(height) : s.height, w = h * s.width / max(s.height, 1)
        return CGSize(width: max(2, (w / 2).rounded() * 2), height: max(2, (h / 2).rounded() * 2))
    }
    func bitsPerSecond(_ s: CGSize) -> Double {
        let pixels = s.width * s.height * Double(frameRate)
        switch codec { case .proRes: return pixels * 2.4; case .h264: return megabits > 0 ? megabits * 1e6 : max(1.5e6, pixels * 0.16); case .hevc: return megabits > 0 ? megabits * 1e6 : max(1e6, pixels * 0.1) }
    }
}

enum RecorderError: LocalizedError {
    case noScreen, noSpace, graphics, writer(String)
    var errorDescription: String? {
        switch self {
        case .noScreen: "There is no audience screen to record. Add one in the screen setup."
        case .noSpace: "There is not enough free space to record. Free some or choose another folder."
        case .graphics: "The graphics processor is not available, so the picture cannot be recorded."
        case .writer(let s): "Recording stopped: \(s)"
        }
    }
}

/// Records one audience screen as a file: its own copy of the output is drawn off screen, so windows and cables do not matter.
@MainActor final class Recorder: ObservableObject {
    enum Phase { case idle, recording, finishing }
    @Published private(set) var phase = Phase.idle
    @Published private(set) var elapsed = 0.0
    @Published private(set) var dropped = 0
    @Published private(set) var freeBytes: Int64?
    @Published private(set) var lowSpace = false
    @Published private(set) var file: URL?
    @Published private(set) var screenName = ""
    var onError: (String) -> Void = { _ in }
    /// Lets the engine hand out frames when no display drives it.
    var beforeFrame: (Double) -> Void = { _ in }
    static let warnBytes: Int64 = 5 << 30, stopBytes: Int64 = 500 << 20

    private let context: AppContext, bus: AudioBus
    private var stage: OffscreenStage?, sink: MovieSink?, timer: DispatchSourceTimer?, activity: NSObjectProtocol?
    private var begin = 0.0, rate = 30, lastFrame = -1, bitRate = 0.0
    init(context: AppContext, bus: AudioBus) { self.context = context; self.bus = bus }

    static func free(at u: URL) -> Int64? {
        var u = u
        while !FileManager.default.fileExists(atPath: u.path), u.path != "/" { u.deleteLastPathComponent() }
        return try? u.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey]).volumeAvailableCapacityForImportantUsage
    }
    static func newFile(in folder: URL, _ e: String, now: Date = Date()) -> URL {
        let f = DateFormatter(); f.locale = Locale(identifier: "en_US_POSIX"); f.dateFormat = "yyyy-MM-dd HH.mm.ss"
        let base = "Amvon \(f.string(from: now))"
        var u = folder.appendingPathComponent("\(base).\(e)"), n = 2
        while FileManager.default.fileExists(atPath: u.path) { u = folder.appendingPathComponent("\(base) \(n).\(e)"); n += 1 }
        return u
    }
    func start(_ s: RecordingSettings) throws {
        guard phase == .idle else { return }
        let screens = context.workspace.screens.items.filter { !$0.isStage }
        guard let screen = screens.first(where: { $0.id == s.screen }) ?? screens.first else { throw RecorderError.noScreen }
        let folder = s.folderURL
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        freeBytes = Self.free(at: folder)
        if let f = freeBytes, f < Self.stopBytes { throw RecorderError.noSpace }
        let size = s.size(of: screen.size), url = Self.newFile(in: folder, s.fileContainer.rawValue)
        guard let st = OffscreenStage(context: context, screenID: screen.id, size: size) else { throw RecorderError.graphics }
        let k = try MovieSink(url: url, size: size, settings: s)
        begin = hostNow(); rate = s.frameRate; lastFrame = -1; dropped = 0; elapsed = 0; lowSpace = false; bitRate = s.bitsPerSecond(size) + Double(s.audioKilobits) * 1000
        if s.includesAudio { bus.begin(at: begin) }
        stage = st; sink = k; file = url; screenName = screen.name; phase = .recording; context.live.isRecording = true
        activity = ProcessInfo.processInfo.beginActivity(options: [.userInitiated, .idleSystemSleepDisabled], reason: "Recording")
        checkSpace()
        let t = DispatchSource.makeTimerSource(queue: .main)
        t.schedule(deadline: .now(), repeating: 1 / Double(rate), leeway: .milliseconds(1))
        t.setEventHandler { [weak self] in MainActor.assumeIsolated { self?.step() } }
        timer = t; t.resume()
    }
    private func step() {
        guard phase == .recording, let stage, let sink else { return }
        let now = hostNow(), n = Int(((now - begin) * Double(rate) + 0.25).rounded(.down))
        guard n > lastFrame else { return }
        let missed = lastFrame < 0 ? 0 : n - lastFrame - 1
        beforeFrame(now)
        stage.draw(at: now) { b in sink.append(b, frame: n) }
        lastFrame = n
        if bus.isActive, n % 5 == 0, let end = bus.index(at: now - 0.35) { let a = bus.read(upTo: end); sink.append(audio: a.samples, at: a.start) }
        let lost = dropped + missed + sink.takeLost()
        if lost != dropped { dropped = lost }
        if n % max(1, rate / 4) == 0 { elapsed = now - begin }
        if n % (rate * 2) == 0 { checkSpace() }
        if let e = sink.failure { onError(RecorderError.writer(e).localizedDescription); Task { await stop() } }
    }
    private func checkSpace() {
        guard let f = file else { return }
        freeBytes = Self.free(at: f)
        guard let free = freeBytes else { return }
        // Warn below 5 GB or ten more minutes, whichever is larger.
        let low = free < max(Self.warnBytes, Int64(bitRate / 8 * 600))
        if low != lowSpace { lowSpace = low }
        if free < Self.stopBytes { onError("The disk is almost full, so recording was stopped and saved."); Task { await stop() } }
    }
    @discardableResult func stop() async -> URL? {
        guard phase == .recording, let sink else { return nil }
        phase = .finishing
        let end = hostNow()
        timer?.cancel(); timer = nil; stage = nil; elapsed = end - begin
        if bus.isActive {
            // Sound of the last moments is still on its way through the mix.
            try? await Task.sleep(nanoseconds: 400_000_000)
            if let e = bus.index(at: end) { let a = bus.read(upTo: e); sink.append(audio: a.samples, at: a.start) }
            bus.end()
        }
        let error = await sink.finish(at: end - begin)
        self.sink = nil; phase = .idle; context.live.isRecording = false
        if let a = activity { ProcessInfo.processInfo.endActivity(a); activity = nil }
        if let error { onError(RecorderError.writer(error).localizedDescription) }
        return file
    }
}

/// Draws a screen's picture off screen into pixel buffers the encoder can take.
@MainActor final class OffscreenStage {
    private let picture: any ScreenPicture, renderer: FrameRenderer
    private var cache: CVMetalTextureCache?, pool: CVPixelBufferPool?

    init?(context: AppContext, screenID: UUID, size: CGSize) {
        // Slides are laid out for two pixels per point, so half the size gives one to one.
        picture = makePicture(context, screenID)
        picture.resize(to: CGSize(width: size.width / 2, height: size.height / 2), scale: 2)
        // What is on air already should be there from the first frame instead of fading in.
        picture.refresh(animated: false)
        guard let r = FrameRenderer(picture.root, size: size, scale: 2) else { return nil }
        renderer = r
        CVMetalTextureCacheCreate(nil, nil, r.device, nil, &cache)
        CVPixelBufferPoolCreate(nil, [kCVPixelBufferPoolMinimumBufferCountKey: 6] as CFDictionary, [kCVPixelBufferPixelFormatTypeKey: kCVPixelFormatType_32BGRA, kCVPixelBufferWidthKey: Int(size.width), kCVPixelBufferHeightKey: Int(size.height),
            kCVPixelBufferIOSurfacePropertiesKey: [:] as [String: Any], kCVPixelBufferMetalCompatibilityKey: true] as CFDictionary, &pool)
        guard cache != nil, pool != nil else { return nil }
    }
    func draw(at host: Double, done: @escaping @Sendable (CVPixelBuffer) -> Void) {
        var b: CVPixelBuffer?, t: CVMetalTexture?
        guard let pool, let cache, CVPixelBufferPoolCreatePixelBuffer(nil, pool, &b) == kCVReturnSuccess, let b,
              CVMetalTextureCacheCreateTextureFromImage(nil, cache, b, nil, .bgra8Unorm, CVPixelBufferGetWidth(b), CVPixelBufferGetHeight(b), 0, &t) == kCVReturnSuccess, let t, let texture = CVMetalTextureGetTexture(t) else { return }
        for (k, v) in [(kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2), (kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_sRGB), (kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2)] { CVBufferSetAttachment(b, k, v, .shouldPropagate) }
        renderer.render(at: host, into: texture)
        guard let c = renderer.queue.makeCommandBuffer() else { return }
        nonisolated(unsafe) let buffer = b, keep = t
        c.addCompletedHandler { _ in _ = keep; done(buffer) }
        c.commit()
    }
}

/// Encodes on its own queue, so a slow disk never holds up the show.
final class MovieSink: @unchecked Sendable {
    private let writer: AVAssetWriter, video: AVAssetWriterInput, adaptor: AVAssetWriterInputPixelBufferAdaptor, audio: AVAssetWriterInput?
    private let queue = DispatchQueue(label: "amvon.recorder", qos: .userInitiated), lock = NSLock()
    private let rate: Int32
    private var lost = 0, error: String?, last = -1, waiting: [CMSampleBuffer] = []
    private var format: CMAudioFormatDescription?

    init(url: URL, size: CGSize, settings s: RecordingSettings) throws {
        writer = try AVAssetWriter(outputURL: url, fileType: s.fileContainer == .mov ? .mov : .mp4)
        // Parts are closed as it goes, so a crash or power cut loses seconds, not the service.
        writer.movieFragmentInterval = CMTime(10)
        rate = Int32(s.frameRate)
        var v: [String: Any] = [AVVideoWidthKey: Int(size.width), AVVideoHeightKey: Int(size.height),
            AVVideoColorPropertiesKey: [AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2, AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2, AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2]]
        switch s.codec {
        case .proRes: v[AVVideoCodecKey] = AVVideoCodecType.proRes422
        case .h264, .hevc:
            v[AVVideoCodecKey] = s.codec == .h264 ? AVVideoCodecType.h264 : .hevc
            v[AVVideoCompressionPropertiesKey] = [AVVideoAverageBitRateKey: Int(s.bitsPerSecond(size)), AVVideoExpectedSourceFrameRateKey: s.frameRate, AVVideoMaxKeyFrameIntervalKey: s.frameRate * 2, AVVideoAllowFrameReorderingKey: false]
        }
        video = AVAssetWriterInput(mediaType: .video, outputSettings: v); video.expectsMediaDataInRealTime = true
        adaptor = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: video, sourcePixelBufferAttributes: nil)
        audio = s.includesAudio ? AVAssetWriterInput(mediaType: .audio, outputSettings: [AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: AudioBus.rate, AVNumberOfChannelsKey: 2, AVEncoderBitRateKey: s.audioKilobits * 1000]) : nil
        audio?.expectsMediaDataInRealTime = true
        for i in [video, audio].compactMap({ $0 }) { guard writer.canAdd(i) else { throw RecorderError.writer("these settings do not work together.") }; writer.add(i) }
        guard writer.startWriting() else { throw writer.error ?? RecorderError.writer("the file could not be created.") }
        writer.startSession(atSourceTime: .zero)
        var d = AudioStreamBasicDescription(mSampleRate: AudioBus.rate, mFormatID: kAudioFormatLinearPCM, mFormatFlags: kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, mBytesPerPacket: 8, mFramesPerPacket: 1, mBytesPerFrame: 8, mChannelsPerFrame: 2, mBitsPerChannel: 32, mReserved: 0)
        CMAudioFormatDescriptionCreate(allocator: nil, asbd: &d, layoutSize: 0, layout: nil, magicCookieSize: 0, magicCookie: nil, extensions: nil, formatDescriptionOut: &format)
    }
    var failure: String? { lock.withLock { error } }
    func takeLost() -> Int { lock.withLock { let l = lost; lost = 0; return l } }
    func append(_ b: CVPixelBuffer, frame n: Int) {
        nonisolated(unsafe) let b = b
        queue.async { [self] in
            guard n > last, writer.status == .writing else { return check() }
            guard video.isReadyForMoreMediaData else { lock.withLock { lost += 1 }; return }
            last = n
            if !adaptor.append(b, withPresentationTime: CMTime(value: CMTimeValue(n), timescale: rate)) { check() }
        }
    }
    func append(audio s: [Float], at start: Int) {
        guard !s.isEmpty else { return }
        queue.async { [self] in
            var block: CMBlockBuffer?, sample: CMSampleBuffer?
            let bytes = s.count * 4
            guard let format, CMBlockBufferCreateWithMemoryBlock(allocator: nil, memoryBlock: nil, blockLength: bytes, blockAllocator: nil, customBlockSource: nil, offsetToData: 0, dataLength: bytes, flags: kCMBlockBufferAssureMemoryNowFlag, blockBufferOut: &block) == noErr, let block else { return }
            _ = s.withUnsafeBytes { CMBlockBufferReplaceDataBytes(with: $0.baseAddress!, blockBuffer: block, offsetIntoDestination: 0, dataLength: bytes) }
            CMAudioSampleBufferCreateReadyWithPacketDescriptions(allocator: nil, dataBuffer: block, formatDescription: format, sampleCount: s.count / 2, presentationTimeStamp: CMTime(value: CMTimeValue(start), timescale: CMTimeScale(AudioBus.rate)), packetDescriptions: nil, sampleBufferOut: &sample)
            if let sample { waiting.append(sample) }
            flushAudio()
        }
    }
    private func flushAudio() {
        guard let audio, writer.status == .writing else { return check() }
        while let f = waiting.first, audio.isReadyForMoreMediaData { waiting.removeFirst(); if !audio.append(f) { check(); return } }
    }
    private func check() { if writer.status == .failed { let e = writer.error?.localizedDescription ?? "the file could not be written."; lock.withLock { error = error ?? e } } }
    /// Returns a message when the file could not be completed.
    func finish(at end: Double) async -> String? {
        await withCheckedContinuation { (c: CheckedContinuation<Void, Never>) in
            queue.async { [self] in
                // The encoder may need a moment before it takes the last sound.
                for _ in 0..<100 where !waiting.isEmpty { flushAudio(); if !waiting.isEmpty { usleep(10_000) } }
                if writer.status == .writing { video.markAsFinished(); audio?.markAsFinished(); writer.endSession(atSourceTime: CMTime(end)); writer.finishWriting { c.resume() } } else { c.resume() }
            }
        }
        return writer.status == .completed ? nil : writer.error?.localizedDescription ?? "the file could not be completed."
    }
}
