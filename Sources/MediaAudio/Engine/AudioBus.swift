import AVFoundation
import MediaToolbox

/// Collects what every player and input produces into one 48 kHz stereo stream for the recorder.
/// Sources place their samples by host time, so sound and picture line up. Without a recording it costs nothing.
final class AudioBus: @unchecked Sendable {
    static let rate = 48000.0
    private static let capacity = Int(rate) * 8
    let queue = DispatchQueue(label: "amvon.audio.mix", qos: .userInitiated)
    private let lock = NSLock()
    private var ring = [Float](repeating: 0, count: capacity * 2)
    private var origin: Double?
    private var position = 0
    /// A line of its own for those who listen while it plays. The recorder reads the first one at its own pace.
    let live: AudioBus?
    init(hasLive: Bool = true) { live = hasLive ? AudioBus(hasLive: false) : nil }

    var isActive: Bool { lock.withLock { origin != nil } }
    /// Somebody needs the sound, for a recording or at once.
    var isWanted: Bool { isActive || live?.isActive == true }
    func begin(at host: Double) { lock.withLock { origin = host; position = 0; for i in ring.indices { ring[i] = 0 } } }
    func end() { lock.withLock { origin = nil } }
    func index(at host: Double) -> Int? { lock.withLock { origin.map { Int(((host - $0) * Self.rate).rounded()) } } }
    /// Adds interleaved stereo samples; the gain runs from `from` to `to` across them.
    func add(_ samples: [Float], at index: Int, from: Float = 1, to: Float = 1) {
        lock.withLock {
            guard origin != nil else { return }
            let n = samples.count / 2
            for i in max(0, position - index)..<max(max(0, position - index), n) {
                let k = index + i
                guard k < position + Self.capacity else { break }
                let g = from + (to - from) * Float(i) / Float(n), at = k % Self.capacity * 2
                ring[at] += samples[i * 2] * g; ring[at + 1] += samples[i * 2 + 1] * g
            }
        }
    }
    /// Next samples in order, limited to full range, up to but not including `end`.
    func read(upTo end: Int) -> (start: Int, samples: [Float]) {
        lock.withLock {
            let start = position, n = min(max(0, end - position), Self.capacity)
            var out = [Float](repeating: 0, count: n * 2)
            for i in 0..<n {
                let at = (start + i) % Self.capacity * 2
                out[i * 2] = max(-1, min(1, ring[at])); out[i * 2 + 1] = max(-1, min(1, ring[at + 1]))
                ring[at] = 0; ring[at + 1] = 0
            }
            position += n
            return (start, out)
        }
    }
}

/// Turns blocks of any PCM format with a time stamp into samples on the bus.
final class BusSource: @unchecked Sendable {
    private let bus: AudioBus
    private var converter: AVAudioConverter?
    private var next: Int?
    private var lastGain: Float = 0
    private let live: BusSource?
    private static let format = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: AudioBus.rate, channels: 2, interleaved: true)!
    init(_ b: AudioBus) { bus = b; live = b.live.map(BusSource.init) }

    /// Call on `bus.queue`.
    func write(_ block: AVAudioPCMBuffer, host: Double, gain: Float) {
        live?.write(block, host: host, gain: gain)
        guard bus.isActive else { next = nil; return }
        if converter?.inputFormat != block.format {
            converter = AVAudioConverter(from: block.format, to: Self.format); next = nil
            if block.format.channelCount == 1 { converter?.channelMap = [0, 0] } else if block.format.channelCount > 2 { converter?.downmix = true }
        }
        guard let converter, let target = bus.index(at: host),
              let out = AVAudioPCMBuffer(pcmFormat: Self.format, frameCapacity: AVAudioFrameCount(Double(block.frameLength) * AudioBus.rate / block.format.sampleRate) + 64) else { return }
        var given = false
        converter.convert(to: out, error: nil) { _, status in
            if given { status.pointee = .noDataNow; return nil }
            given = true; status.pointee = .haveData; return block
        }
        guard out.frameLength > 0, let p = out.floatChannelData?[0] else { return }
        var s = Array(UnsafeBufferPointer(start: p, count: Int(out.frameLength) * 2))
        var at = target
        if let n = next {
            let off = target - n
            // Audio hardware and the host clock drift apart by a few parts per million. One sample per block absorbs that without a click.
            if abs(off) < Int(AudioBus.rate / 5) { at = n; if abs(off) > 96 { s = Self.stretch(s, by: off.signum()) } }
        }
        bus.add(s, at: at, from: next == nil ? gain : lastGain, to: gain)
        lastGain = gain; next = at + s.count / 2
    }
    func reset() { live?.reset(); next = nil; converter?.reset() }
    private static func stretch(_ s: [Float], by d: Int) -> [Float] {
        let n = s.count / 2, m = n + d
        guard n > 2, m > 1 else { return s }
        return (0..<m).flatMap { i -> [Float] in
            let x = Double(i) * Double(n - 1) / Double(m - 1), a = min(Int(x), n - 2), f = Float(x - Double(a))
            return [s[a * 2] * (1 - f) + s[a * 2 + 2] * f, s[a * 2 + 1] * (1 - f) + s[a * 2 + 3] * f]
        }
    }
}

/// Listens to one player item. The tap sees the sound before the player's volume, so muted players can be recorded and tested too.
final class PlayerTap: @unchecked Sendable {
    private let bus: AudioBus, source: BusSource
    private let lock = NSLock()
    private var format: AVAudioFormat?
    private var gain: Float = 0
    private var clock: CMTimebase?
    /// Where playback was told to start. Blocks fetched before the clock runs are placed with it.
    private var anchor: (media: Double, host: Double)?
    private var waiting: [(AVAudioPCMBuffer, Double)] = []

    init(_ b: AudioBus) { bus = b; source = BusSource(b) }
    func setGain(_ g: Double) { lock.withLock { gain = Float(g) } }
    func attach(clock c: CMTimebase?) { lock.withLock { clock = c } }
    func started(media: Double, host: Double) {
        lock.withLock { anchor = (media, host) }
        bus.queue.async { [self] in let w = waiting; waiting = []; w.forEach { place($0.0, $0.1) } }
    }
    func stopped() { lock.withLock { anchor = nil }; bus.queue.async { [self] in waiting = []; source.reset() } }

    /// Builds the audio mix for an item. The mix keeps this object alive for as long as sound may still arrive.
    func mix(for track: AVAssetTrack) -> AVAudioMix? {
        var calls = MTAudioProcessingTapCallbacks(
            version: kMTAudioProcessingTapCallbacksVersion_0, clientInfo: Unmanaged.passRetained(self).toOpaque(),
            init: { _, info, storage in storage.pointee = info },
            finalize: { Unmanaged<PlayerTap>.fromOpaque(MTAudioProcessingTapGetStorage($0)).release() },
            prepare: { tap, _, f in PlayerTap.of(tap).lock.withLock { PlayerTap.of(tap).format = AVAudioFormat(streamDescription: f) } },
            unprepare: { _ in },
            process: { tap, count, _, list, got, flags in
                var range = CMTimeRange.invalid
                guard MTAudioProcessingTapGetSourceAudio(tap, count, list, flags, &range, got) == noErr else { return }
                PlayerTap.of(tap).receive(list, frames: got.pointee, at: range.start)
            })
        var tap: MTAudioProcessingTap?
        guard MTAudioProcessingTapCreate(kCFAllocatorDefault, &calls, kMTAudioProcessingTapCreationFlag_PostEffects, &tap) == noErr, let tap else { Unmanaged.passUnretained(self).release(); return nil }
        let p = AVMutableAudioMixInputParameters(track: track), m = AVMutableAudioMix()
        p.audioTapProcessor = tap; m.inputParameters = [p]
        return m
    }
    private static func of(_ t: MTAudioProcessingTap) -> PlayerTap { Unmanaged<PlayerTap>.fromOpaque(MTAudioProcessingTapGetStorage(t)).takeUnretainedValue() }
    private func receive(_ list: UnsafeMutablePointer<AudioBufferList>, frames: Int, at time: CMTime) {
        guard bus.isWanted, frames > 0, time.isNumeric, let f = lock.withLock({ format }), let copy = AVAudioPCMBuffer(pcmFormat: f, frameCapacity: AVAudioFrameCount(frames)) else { return }
        copy.frameLength = AVAudioFrameCount(frames)
        for (a, b) in zip(UnsafeMutableAudioBufferListPointer(list), UnsafeMutableAudioBufferListPointer(copy.mutableAudioBufferList)) {
            guard let from = a.mData, let to = b.mData else { return }
            memcpy(to, from, Int(min(a.mDataByteSize, b.mDataByteSize)))
        }
        bus.queue.async { [self] in place(copy, time.seconds) }
    }
    private func place(_ b: AVAudioPCMBuffer, _ media: Double) {
        let (g, c, a) = lock.withLock { (gain, clock, anchor) }
        if let a, media - a.media < 1 { source.write(b, host: a.host + media - a.media, gain: g) }
        else if let c, CMTimebaseGetRate(c) != 0 {
            let host = CMSyncConvertTime(CMTime(seconds: media, preferredTimescale: 1_000_000), from: c, to: CMClockGetHostTimeClock()).seconds
            if host.isFinite { source.write(b, host: host, gain: g) }
        } else if waiting.count < 40 { waiting.append((b, media)) }
    }
}
