import AVFoundation

enum Waveform {
    /// Loudest sample in each of `count` equal parts, scaled so the loudest part is 1.
    static func peaks(_ u: URL, count: Int) -> [Float] {
        guard let f = try? AVAudioFile(forReading: u), f.length > 0, let b = AVAudioPCMBuffer(pcmFormat: f.processingFormat, frameCapacity: 65536) else { return [] }
        var out = [Float](repeating: 0, count: count), at = 0
        while (try? f.read(into: b)) != nil, b.frameLength > 0, let d = b.floatChannelData {
            for i in stride(from: 0, to: Int(b.frameLength), by: 4) { let k = min(count - 1, (at + i) * count / Int(f.length)); out[k] = max(out[k], abs(d[0][i])) }
            at += Int(b.frameLength)
        }
        let top = max(out.max() ?? 0, 0.0001)
        return out.map { $0 / top }
    }
}
