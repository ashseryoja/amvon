import Foundation

/// Hours, minutes, seconds and frames as written on tape.
struct Timecode: Hashable, Codable, Sendable {
    enum Rate: String, Codable, CaseIterable, Sendable { case film23976, film24, pal25, ntscDrop, ntsc2997, video30
        var frames: Int { switch self { case .film23976, .film24: 24; case .pal25: 25; default: 30 } }
        var perSecond: Double { switch self { case .film23976: 24000 / 1001.0; case .film24: 24; case .pal25: 25; case .ntscDrop, .ntsc2997: 30000 / 1001.0; case .video30: 30 } }
        var title: String { switch self { case .film23976: "23.976"; case .film24: "24"; case .pal25: "25"; case .ntscDrop: "29.97 drop frame"; case .ntsc2997: "29.97"; case .video30: "30" } }
    }
    var hours = 0, minutes = 0, seconds = 0, frames = 0, rate = Rate.video30

    init(hours: Int = 0, minutes: Int = 0, seconds: Int = 0, frames: Int = 0, rate: Rate) { (self.hours, self.minutes, self.seconds, self.frames, self.rate) = (hours, minutes, seconds, frames, rate) }
    /// Frames since midnight. Drop frame skips two numbers a minute, except every tenth.
    var count: Int {
        let m = hours * 60 + minutes, all = (m * 60 + seconds) * rate.frames + frames
        return rate == .ntscDrop ? all - 2 * (m - m / 10) : all
    }
    init(count c: Int, rate: Rate) {
        var n = max(0, c); let day = rate == .ntscDrop ? 2_589_408 : 86400 * rate.frames
        n %= day
        if rate == .ntscDrop { let d = n / 17982, m = n % 17982; n += 18 * d + (m < 2 ? 0 : 2 * ((m - 2) / 1798)) }
        let f = rate.frames
        self.init(hours: n / f / 3600, minutes: n / f / 60 % 60, seconds: n / f % 60, frames: n % f, rate: rate)
    }
    init(time: Double, rate: Rate) { self.init(count: Int((time * rate.perSecond + 1e-6).rounded(.down)), rate: rate) }
    /// Real seconds since midnight.
    var time: Double { Double(count) / rate.perSecond }
    var isValid: Bool { (0..<24).contains(hours) && (0..<60).contains(minutes) && (0..<60).contains(seconds) && (0..<rate.frames).contains(frames) }
    var text: String { String(format: "%02d:%02d:%02d%@%02d", hours, minutes, seconds, rate == .ntscDrop ? ";" : ":", frames) }
    /// Reads `1:02:03:04`, `02:03` or `90`.
    init?(text: String, rate: Rate) {
        let p = text.split(whereSeparator: { ":;.".contains($0) }).map { Int($0) }
        guard !p.isEmpty, p.count <= 4, !p.contains(nil) else { return nil }
        let v = p.compactMap { $0 }
        switch v.count {
        case 4: self.init(hours: v[0], minutes: v[1], seconds: v[2], frames: v[3], rate: rate)
        case 3: self.init(hours: v[0], minutes: v[1], seconds: v[2], rate: rate)
        case 2: self.init(minutes: v[0], seconds: v[1], rate: rate)
        default: guard v[0] < 86400 else { return nil }; self.init(hours: v[0] / 3600, minutes: v[0] / 60 % 60, seconds: v[0] % 60, rate: rate)
        }
        guard isValid else { return nil }
    }
}

/// Decodes linear timecode, the kind recorded as sound. One zero crossing per bit is a 0, two are a 1; sixteen fixed bits end each frame.
struct LTCDecoder {
    struct Frame: Equatable { var timecode: Timecode; /// Samples consumed when the frame ended.
        var end: Int }
    /// Nil works the rate out from the signal.
    var rate: Timecode.Rate?
    private let sampleRate: Double
    private var high = false, peak: Float = 0, since = 0.0, bit: Double, half = false, position = 0
    private var low: UInt64 = 0, sync: UInt16 = 0, bits = 0, lastEnd: Int?, length: Double?

    init(sampleRate: Double, rate: Timecode.Rate? = nil) { self.sampleRate = sampleRate; self.rate = rate; bit = sampleRate / 2200 }

    mutating func read<S: Sequence>(_ samples: S) -> [Frame] where S.Element == Float {
        var out: [Frame] = []
        for x in samples {
            position += 1; since += 1
            peak = max(abs(x), peak * 0.9998)
            let level = max(0.002, peak * 0.15) // crossings smaller than this are noise
            if high ? x < -level : x > level { high.toggle(); if let f = crossing(since) { out.append(f) }; since = 0 }
        }
        return out
    }
    private mutating func crossing(_ d: Double) -> Frame? {
        if d > bit * 1.6 || d < bit * 0.3 { half = false; bits = 0; if d > bit * 1.6 { bit = sampleRate / 2200 }; return nil }
        if d < bit * 0.75 {
            bit += (d * 2 - bit) * 0.05
            if !half { half = true; return nil }
            half = false; return push(1)
        }
        bit += (d - bit) * 0.05
        guard !half else { half = false; bits = 0; return nil } // out of step by half a bit: this crossing starts a new one
        return push(0)
    }
    private mutating func push(_ b: UInt64) -> Frame? {
        // 80 bits, oldest first: 64 of data, then 16 of sync.
        low = low >> 1 | UInt64(sync >> 15) << 63; sync = sync << 1 | UInt16(b); bits += 1
        guard sync == 0x3ffd else { return nil }
        defer { bits = 0; lastEnd = position }
        guard bits >= 80 else { return nil }
        func n(_ at: Int, _ w: Int) -> Int { Int(low >> UInt64(at) & (1 << UInt64(w) - 1)) }
        if let lastEnd { let l = Double(position - lastEnd); length = length.map { abs(l - $0) < $0 * 0.1 ? $0 + (l - $0) * 0.1 : l } ?? l }
        let drop = n(10, 1) == 1
        let nominal = length.map { sampleRate / $0 }
        let r = rate ?? (drop ? .ntscDrop : nominal.map { $0 < 24.5 ? .film24 : $0 < 27 ? .pal25 : .video30 })
        guard let r, n(0, 4) < 10, n(16, 4) < 10, n(32, 4) < 10, n(48, 4) < 10 else { return nil }
        let t = Timecode(hours: n(56, 2) * 10 + n(48, 4), minutes: n(40, 3) * 10 + n(32, 4), seconds: n(24, 3) * 10 + n(16, 4), frames: n(8, 2) * 10 + n(0, 4), rate: r)
        return t.isValid ? Frame(timecode: t, end: position) : nil
    }
}

/// Puts MIDI timecode together: eight quarter frames, or one full message when the sender jumps.
struct MTCDecoder {
    private var pieces = [Int](repeating: 0, count: 8), next = 0
    private static let rates: [Timecode.Rate] = [.film24, .pal25, .ntscDrop, .video30]
    /// The time now, not when the first piece was sent.
    mutating func read(_ m: MIDIMessage) -> (timecode: Timecode, isRunning: Bool)? {
        let b = m.bytes
        if b.count == 2, b[0] == 0xf1 {
            let i = Int(b[1] >> 4 & 7)
            if i != next { next = 0; if i != 0 { return nil } }
            pieces[i] = Int(b[1] & 15); next = i + 1
            guard i == 7 else { return nil }
            next = 0
            let t = Timecode(hours: pieces[6] | (pieces[7] & 1) << 4, minutes: pieces[4] | pieces[5] << 4, seconds: pieces[2] | pieces[3] << 4, frames: pieces[0] | pieces[1] << 4, rate: Self.rates[pieces[7] >> 1 & 3])
            return t.isValid ? (Timecode(count: t.count + 2, rate: t.rate), true) : nil // two frames passed while it was sent
        }
        if b.count == 10, b[0] == 0xf0, b[1] == 0x7f, b[3] == 1, b[4] == 1 {
            next = 0
            let t = Timecode(hours: Int(b[5] & 31), minutes: Int(b[6]), seconds: Int(b[7]), frames: Int(b[8]), rate: Self.rates[Int(b[5] >> 5 & 3)])
            return t.isValid ? (t, false) : nil
        }
        return nil
    }
}
