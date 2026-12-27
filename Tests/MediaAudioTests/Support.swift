import AVFoundation
import AppKit
import Core
import Render
@testable import MediaAudio

/// Clips and tones made on the spot in a temporary folder. Nothing is ever played out loud.
enum Make {
    static func folder() -> URL { let u = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-media-tests/\(UUID().uuidString)"); try! FileManager.default.createDirectory(at: u, withIntermediateDirectories: true); return u }
    struct Look { var r = 0.0, g = 0.0, b = 0.0; static let red = Look(r: 1), green = Look(g: 1), blue = Look(b: 1), black = Look(), grey = Look(r: 0.5, g: 0.5, b: 0.5), white = Look(r: 1, g: 1, b: 1) }

    /// `picture` and `sound` are asked for every moment in seconds.
    static func clip(_ url: URL, seconds: Double, size: CGSize = CGSize(width: 320, height: 180), rate: Int = 30, turned: Bool = false, left: Look? = nil, picture: (Double) -> Look, sound: ((Double) -> Double)? = nil) async throws {
        let w = try AVAssetWriter(outputURL: url, fileType: url.pathExtension == "mp4" ? .mp4 : .mov)
        let v = AVAssetWriterInput(mediaType: .video, outputSettings: [AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: Int(size.width), AVVideoHeightKey: Int(size.height),
            AVVideoColorPropertiesKey: [AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2, AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2, AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2]])
        if turned { v.transform = CGAffineTransform(a: 0, b: 1, c: -1, d: 0, tx: size.height, ty: 0) }
        let a = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: v, sourcePixelBufferAttributes: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA, kCVPixelBufferWidthKey as String: Int(size.width), kCVPixelBufferHeightKey as String: Int(size.height)])
        w.add(v)
        let s = sound.map { _ in AVAssetWriterInput(mediaType: .audio, outputSettings: [AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: 44100, AVNumberOfChannelsKey: 1, AVEncoderBitRateKey: 96000]) }
        if let s { w.add(s) }
        guard w.startWriting() else { throw w.error! }
        w.startSession(atSourceTime: .zero)
        // Both tracks advance together: a writer stops taking one while it waits for the other.
        let frames = Int(seconds * Double(rate)), total = s == nil ? 0 : Int(seconds * 44100), f = AVAudioFormat(commonFormat: .pcmFormatInt16, sampleRate: 44100, channels: 1, interleaved: true)!
        var i = 0, at = 0, idle = 0
        while i < frames || at < total {
            var moved = false
            if i < frames, v.isReadyForMoreMediaData {
                var b: CVPixelBuffer?; CVPixelBufferPoolCreatePixelBuffer(nil, a.pixelBufferPool!, &b)
                fill(b!, picture(Double(i) / Double(rate)), left: left)
                a.append(b!, withPresentationTime: CMTime(value: Int64(i), timescale: Int32(rate)))
                i += 1; moved = true; if i == frames { v.markAsFinished() }
            }
            if at < total, let s, let sound, s.isReadyForMoreMediaData {
                let n = min(2048, total - at), p = AVAudioPCMBuffer(pcmFormat: f, frameCapacity: AVAudioFrameCount(n))!
                p.frameLength = AVAudioFrameCount(n)
                for i in 0..<n { p.int16ChannelData![0][i] = Int16(sound(Double(at + i) / 44100) * 32000) }
                var sample: CMSampleBuffer?, timing = CMSampleTimingInfo(duration: CMTime(value: 1, timescale: 44100), presentationTimeStamp: CMTime(value: Int64(at), timescale: 44100), decodeTimeStamp: .invalid)
                CMSampleBufferCreate(allocator: nil, dataBuffer: nil, dataReady: false, makeDataReadyCallback: nil, refcon: nil, formatDescription: f.formatDescription, sampleCount: n, sampleTimingEntryCount: 1, sampleTimingArray: &timing, sampleSizeEntryCount: 0, sampleSizeArray: nil, sampleBufferOut: &sample)
                CMSampleBufferSetDataBufferFromAudioBufferList(sample!, blockBufferAllocator: nil, blockBufferMemoryAllocator: nil, flags: 0, bufferList: p.audioBufferList)
                s.append(sample!); at += n; moved = true; if at >= total { s.markAsFinished() }
            }
            idle = moved ? 0 : idle + 1
            if idle > 5000 { throw CocoaError(.fileWriteUnknown) }
            if !moved { try await Task.sleep(nanoseconds: 1_000_000) }
        }
        await w.finishWriting()
        if let e = w.error { throw e }
    }
    static func fill(_ b: CVPixelBuffer, _ all: Look, left: Look?) {
        CVPixelBufferLockBaseAddress(b, []); defer { CVPixelBufferUnlockBaseAddress(b, []) }
        let p = CVPixelBufferGetBaseAddress(b)!.assumingMemoryBound(to: UInt8.self), row = CVPixelBufferGetBytesPerRow(b)
        for y in 0..<CVPixelBufferGetHeight(b) { for x in 0..<CVPixelBufferGetWidth(b) { let c = x < CVPixelBufferGetWidth(b) / 2 ? left ?? all : all, q = p + y * row + x * 4; q[0] = UInt8(c.b * 255); q[1] = UInt8(c.g * 255); q[2] = UInt8(c.r * 255); q[3] = 255 } }
    }
    static func tone(_ url: URL, seconds: Double, hertz: Double = 440, level: Double = 0.5) throws {
        let f = AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 2)!, n = Int(seconds * 48000), b = AVAudioPCMBuffer(pcmFormat: f, frameCapacity: AVAudioFrameCount(n))!
        b.frameLength = AVAudioFrameCount(n)
        for i in 0..<n { let v = Float(sin(Double(i) / 48000 * hertz * 2 * .pi) * level); b.floatChannelData![0][i] = v; b.floatChannelData![1][i] = v }
        let file = try AVAudioFile(forWriting: url, settings: [AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: 48000, AVNumberOfChannelsKey: 2, AVLinearPCMBitDepthKey: 16, AVLinearPCMIsFloatKey: false, AVLinearPCMIsBigEndianKey: false])
        try file.write(from: b)
    }
    static func picture(_ url: URL, _ c: Look, size: CGSize = CGSize(width: 64, height: 36)) {
        let x = CGContext(data: nil, width: Int(size.width), height: Int(size.height), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        x.setFillColor(CGColor(srgbRed: c.r, green: c.g, blue: c.b, alpha: 1)); x.fill(CGRect(origin: .zero, size: size))
        let d = CGImageDestinationCreateWithURL(url as CFURL, "public.png" as CFString, 1, nil)!; CGImageDestinationAddImage(d, x.makeImage()!, nil); CGImageDestinationFinalize(d)
    }
}

/// A workspace of its own with a silent engine.
@MainActor final class Bench {
    let root = Make.folder(), context: AppContext, module = MediaAudioModule()
    var engine: MediaEngine { module.engine! }
    var live: LiveState { context.live }
    var library: MediaLibrary { engine.library }
    init() {
        context = AppContext(workspace: Workspace(root: root.appendingPathComponent("workspace")))
        module.activate(context, silent: true, cacheFolder: root.appendingPathComponent("cache"))
        engine.settings.value.copiesFiles = false
        live.mediaTransition = .init(.dissolve, duration: 0.3)
    }
    deinit { try? FileManager.default.removeItem(at: root) }
    func file(_ n: String) -> URL { root.appendingPathComponent(n) }
    func item(_ u: URL, _ k: MediaItem.Kind = .video, _ change: (inout MediaItem) -> Void = { _ in }) -> MediaItem { var i = MediaItem(name: u.deletingPathExtension().lastPathComponent, path: u.path, kind: k); change(&i); return i }
    /// Puts items in one playlist and returns its identifier.
    @discardableResult func bin(_ items: [MediaItem], audio: Bool = false) -> UUID { let id = library.addPlaylist("Test", audio: audio); library.change(playlist: id) { $0.items = items }; return id }
    func clip(_ n: String = "clip.mov", seconds: Double = 1, picture: @escaping (Double) -> Make.Look = { _ in .red }, sound: ((Double) -> Double)? = nil) async throws -> URL { let u = file(n); try await Make.clip(u, seconds: seconds, picture: picture, sound: sound); return u }
}
/// Waits for something to become true; false when it does not in time.
@MainActor func soon(_ limit: Double = 5, _ what: () -> Bool) async -> Bool {
    let end = hostNow() + limit
    while !what() { if hostNow() > end { return false }; try? await Task.sleep(nanoseconds: 5_000_000) }
    return true
}
@MainActor func pause(_ s: Double) async { try? await Task.sleep(nanoseconds: UInt64(s * 1e9)) }

/// Colour in the middle of what a feed shows, 0…1.
@MainActor func colour(_ s: SurfaceFeed.Shown?, x: Double = 0.5, y: Double = 0.5) -> Make.Look? {
    guard let c = s?.contents else { return nil }
    if CFGetTypeID(c as CFTypeRef) == IOSurfaceGetTypeID() {
        let f = c as! IOSurfaceRef
        IOSurfaceLock(f, .readOnly, nil); defer { IOSurfaceUnlock(f, .readOnly, nil) }
        let p = IOSurfaceGetBaseAddress(f).assumingMemoryBound(to: UInt8.self) + Int(Double(IOSurfaceGetHeight(f) - 1) * y) * IOSurfaceGetBytesPerRow(f) + Int(Double(IOSurfaceGetWidth(f) - 1) * x) * 4
        return .init(r: Double(p[2]) / 255, g: Double(p[1]) / 255, b: Double(p[0]) / 255)
    }
    return colour(c as! CGImage, x: x, y: y)
}
func colour(_ i: CGImage, x: Double = 0.5, y: Double = 0.5) -> Make.Look {
    var p = [UInt8](repeating: 0, count: 4)
    let c = CGContext(data: &p, width: 1, height: 1, bitsPerComponent: 8, bytesPerRow: 4, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    c.interpolationQuality = .none
    c.draw(i, in: CGRect(x: -Double(i.width - 1) * x, y: -Double(i.height - 1) * (1 - y), width: Double(i.width), height: Double(i.height)))
    return .init(r: Double(p[0]) / 255, g: Double(p[1]) / 255, b: Double(p[2]) / 255)
}
/// Sound of a file as mono samples at 48 kHz, and the times of its video frames.
func readBack(_ u: URL) async throws -> (sound: [Float], frames: [(time: Double, colour: Make.Look)], size: CGSize) {
    let asset = AVURLAsset(url: u), r = try AVAssetReader(asset: asset)
    let vt = try await asset.loadTracks(withMediaType: .video).first!, at = try await asset.loadTracks(withMediaType: .audio).first
    let v = AVAssetReaderTrackOutput(track: vt, outputSettings: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA]); r.add(v)
    let a = at.map { AVAssetReaderTrackOutput(track: $0, outputSettings: [AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: 48000, AVNumberOfChannelsKey: 1, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true, AVLinearPCMIsNonInterleaved: false, AVLinearPCMIsBigEndianKey: false]) }
    if let a { r.add(a) }
    r.startReading()
    var frames: [(Double, Make.Look)] = [], sound: [Float] = []
    while let s = v.copyNextSampleBuffer() {
        guard let b = CMSampleBufferGetImageBuffer(s) else { continue }
        CVPixelBufferLockBaseAddress(b, .readOnly); defer { CVPixelBufferUnlockBaseAddress(b, .readOnly) }
        let p = CVPixelBufferGetBaseAddress(b)!.assumingMemoryBound(to: UInt8.self) + CVPixelBufferGetHeight(b) / 2 * CVPixelBufferGetBytesPerRow(b) + CVPixelBufferGetWidth(b) / 2 * 4
        frames.append((s.presentationTimeStamp.seconds, .init(r: Double(p[2]) / 255, g: Double(p[1]) / 255, b: Double(p[0]) / 255)))
    }
    if let a { while let s = a.copyNextSampleBuffer(), let b = CMSampleBufferGetDataBuffer(s) { var part = [Float](repeating: 0, count: CMBlockBufferGetDataLength(b) / 4); CMBlockBufferCopyDataBytes(b, atOffset: 0, dataLength: part.count * 4, destination: &part); sound += part } }
    return (sound, frames, try await vt.load(.naturalSize))
}
func loudness(_ s: ArraySlice<Float>) -> Double { s.isEmpty ? 0 : sqrt(Double(s.reduce(0) { $0 + $1 * $1 }) / Double(s.count)) }
