import Foundation

/// A MIDI 1.0 message in the form people use: channels count from 1.
struct MIDIMessage: Hashable, Sendable {
    enum Kind: String, Codable, CaseIterable, Sendable { case note, noteOff, control, program, other }
    var kind: Kind, channel: Int, number: Int, value: Int, bytes: [UInt8]

    init?(_ b: [UInt8]) {
        guard let s = b.first, s >= 0x80 else { return nil }
        bytes = b; channel = Int(s & 15) + 1; number = b.count > 1 ? Int(b[1] & 127) : 0; value = b.count > 2 ? Int(b[2] & 127) : 0
        switch s >> 4 {
        case 8 where b.count == 3: kind = .noteOff
        case 9 where b.count == 3: kind = value == 0 ? .noteOff : .note // many keyboards send note on with no velocity for release
        case 11 where b.count == 3: kind = .control
        case 12 where b.count == 2: kind = .program; value = 127
        default: kind = .other; if s >= 0xf0 { channel = 0 }
        }
    }
    static func noteName(_ n: Int) -> String { ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"][n % 12] + String(n / 12 - 1) }
    var title: String {
        switch kind {
        case .note: "note \(Self.noteName(number)) (\(number)), velocity \(value), channel \(channel)"
        case .noteOff: "release note \(Self.noteName(number)) (\(number)), channel \(channel)"
        case .control: "control \(number) to \(value), channel \(channel)"
        case .program: "program \(number + 1), channel \(channel)"
        case .other: bytes.map { String(format: "%02X", $0) }.joined(separator: " ")
        }
    }
    static func make(_ k: Kind, channel: Int, number: Int, value: Int) -> [UInt8] {
        let c = UInt8(min(15, max(0, channel - 1))), n = UInt8(min(127, max(0, number))), v = UInt8(min(127, max(0, value)))
        switch k { case .note: return [0x90 | c, n, v]; case .noteOff: return [0x80 | c, n, 0]; case .control: return [0xb0 | c, n, v]; case .program: return [0xc0 | c, n]; case .other: return [] }
    }
    /// Splits plain bytes into messages, for example when several were typed in one field.
    static func split(_ bytes: [UInt8]) -> [[UInt8]]? {
        var out: [[UInt8]] = [], i = 0
        while i < bytes.count {
            let s = bytes[i]
            guard s >= 0x80 else { return nil }
            if s == 0xf0 {
                guard let end = bytes[i...].firstIndex(of: 0xf7), bytes[(i + 1)..<end].allSatisfy({ $0 < 0x80 }) else { return nil }
                out.append(Array(bytes[i...end])); i = end + 1; continue
            }
            let n: Int
            switch s { case 0xc0...0xdf, 0xf1, 0xf3: n = 2; case 0xf2, 0x80...0xbf, 0xe0...0xef: n = 3; case 0xf6, 0xf8, 0xfa, 0xfb, 0xfc, 0xfe, 0xff: n = 1; default: return nil }
            guard i + n <= bytes.count, bytes[(i + 1)..<(i + n)].allSatisfy({ $0 < 0x80 }) else { return nil }
            out.append(Array(bytes[i..<(i + n)])); i += n
        }
        return out.isEmpty ? nil : out
    }
}

/// Reads and writes universal MIDI packets, the form CoreMIDI delivers.
struct UMP {
    private var sysex: [UInt8] = []
    static func size(_ word: UInt32) -> Int { switch word >> 28 { case 0, 1, 2, 6, 7: 1; case 3, 4, 8, 9, 10: 2; case 11, 12: 3; default: 4 } }
    mutating func messages(_ words: [UInt32]) -> [MIDIMessage] {
        var out: [MIDIMessage] = [], i = 0
        while i < words.count {
            let w = words[i], n = Self.size(w)
            guard i + n <= words.count else { break }
            let s = UInt8(w >> 16 & 0xff), a = UInt8(w >> 8 & 0x7f), b = UInt8(w & 0x7f)
            switch w >> 28 {
            case 1: let l = s == 0xf1 || s == 0xf3 ? 2 : s == 0xf2 ? 3 : 1; if s >= 0xf1, let m = MIDIMessage(Array([s, a, b].prefix(l))) { out.append(m) }
            case 2: if let m = MIDIMessage((0xc...0xd).contains(s >> 4) ? [s, a] : [s, a, b]) { out.append(m) }
            case 3:
                let v = words[i + 1], count = Int(w >> 16 & 15), status = w >> 20 & 15
                let data = [a, b] + (0..<4).map { UInt8(v >> (24 - $0 * 8) & 0x7f) }
                if status <= 1 { sysex = [0xf0] }
                if !sysex.isEmpty { sysex += data.prefix(min(count, 6)) }
                if sysex.count > 4096 { sysex = [] }
                if status == 0 || status == 3, !sysex.isEmpty { if let m = MIDIMessage(sysex + [0xf7]) { out.append(m) }; sysex = [] }
            default: break
            }
            i += n
        }
        return out
    }
    static func words(_ b: [UInt8]) -> [UInt32] {
        guard let s = b.first else { return [] }
        func at(_ i: Int) -> UInt32 { i < b.count ? UInt32(b[i]) : 0 }
        if s == 0xf0 {
            let data = b.dropFirst().filter { $0 < 0x80 }, parts = stride(from: 0, to: max(1, data.count), by: 6).map { Array(data.dropFirst($0).prefix(6)) }
            return parts.enumerated().flatMap { i, p -> [UInt32] in
                let status: UInt32 = parts.count == 1 ? 0 : i == 0 ? 1 : i == parts.count - 1 ? 3 : 2
                func d(_ j: Int) -> UInt32 { j < p.count ? UInt32(p[j]) : 0 }
                return [3 << 28 | status << 20 | UInt32(p.count) << 16 | d(0) << 8 | d(1), d(2) << 24 | d(3) << 16 | d(4) << 8 | d(5)]
            }
        }
        return [(s >= 0xf0 ? 1 : 2) << 28 | UInt32(s) << 16 | at(1) << 8 | at(2)]
    }
}
