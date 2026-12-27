import Foundation

/// Open Sound Control 1.0 messages and bundles.
struct OSCMessage: Equatable, Sendable {
    enum Value: Equatable, Sendable { case int(Int), float(Double), string(String), bool(Bool) }
    var address: String; var values: [Value] = []

    static let maxPacket = 8 << 10
    /// Nil for anything that is not well formed: datagrams can come from anyone.
    static func parse(_ d: Data) -> [OSCMessage]? { d.count > maxPacket ? nil : parse([UInt8](d), depth: 0) }
    private static func parse(_ b: [UInt8], depth: Int) -> [OSCMessage]? {
        guard depth < 4, b.count >= 4, b.count % 4 == 0 else { return nil }
        var at = 0
        func string() -> String? {
            guard at < b.count, let end = b[at...].firstIndex(of: 0), let s = String(bytes: b[at..<end], encoding: .utf8) else { return nil }
            let next = (end / 4 + 1) * 4
            guard next <= b.count, b[end..<next].allSatisfy({ $0 == 0 }) else { return nil }
            at = next; return s
        }
        func integer(_ n: Int) -> UInt64? { guard at + n <= b.count else { return nil }; defer { at += n }; return b[at..<at + n].reduce(0) { $0 << 8 | UInt64($1) } }
        if b.starts(with: Array("#bundle\0".utf8)) {
            at = 16 // the time tag is not used: a live show acts at once
            guard b.count >= 16 else { return nil }
            var out: [OSCMessage] = []
            while at < b.count {
                guard let n = integer(4).map(Int.init), n > 0, at + n <= b.count, let inner = parse(Array(b[at..<at + n]), depth: depth + 1) else { return nil }
                out += inner; at += n
            }
            return out
        }
        guard let address = string(), address.hasPrefix("/") else { return nil }
        guard at < b.count else { return [OSCMessage(address: address)] } // old senders leave the type list out
        guard let types = string(), types.hasPrefix(",") else { return nil }
        var values: [Value] = []
        for t in types.dropFirst() {
            switch t {
            case "i": guard let v = integer(4) else { return nil }; values.append(.int(Int(Int32(bitPattern: UInt32(v)))))
            case "h": guard let v = integer(8) else { return nil }; values.append(.int(Int(Int64(bitPattern: v))))
            case "f": guard let v = integer(4) else { return nil }; values.append(.float(Double(Float(bitPattern: UInt32(v)))))
            case "d": guard let v = integer(8) else { return nil }; values.append(.float(Double(bitPattern: v)))
            case "s", "S": guard let v = string() else { return nil }; values.append(.string(v))
            case "T": values.append(.bool(true)); case "F": values.append(.bool(false)); case "N", "I": break
            default: return nil
            }
        }
        return [OSCMessage(address: address, values: values)]
    }
    func encoded() -> Data {
        func pad(_ s: String) -> [UInt8] { let u = Array(s.utf8); return u + [UInt8](repeating: 0, count: 4 - u.count % 4) }
        var types = ",", body: [UInt8] = []
        func add(_ v: UInt32) { body += (0..<4).map { UInt8(truncatingIfNeeded: v >> (24 - $0 * 8)) } }
        for v in values {
            switch v { case .int(let i): types += "i"; add(UInt32(bitPattern: Int32(truncatingIfNeeded: i))); case .float(let f): types += "f"; add(Float(f).bitPattern); case .string(let s): types += "s"; body += pad(s); case .bool(let x): types += x ? "T" : "F" }
        }
        return Data(pad(address) + pad(types) + body)
    }

    /// The remote action this message asks for, or nil when it is not one of ours. Buttons send 1 when pressed and 0 when released; only the press counts.
    func action() -> [String: Any]? {
        let p = address.split(separator: "/").map(String.init)
        guard p.first == "amvon", p.count >= 2 else { return nil }
        var first = values.first
        func number(_ v: Value?) -> Double? { switch v { case .int(let i): Double(i); case .float(let f): f; case .bool(let b): b ? 1 : 0; default: nil } }
        func word(_ v: Value?) -> String? { if case .string(let s) = v { return s }; return nil }
        let rest = Array(p.dropFirst()).map { $0.removingPercentEncoding ?? $0 }, isPress = number(first) != 0
        /// A name may be the argument or the last part of the address.
        func named(_ i: Int) -> String? { if rest.count > i { return rest[i...].joined(separator: "/") }; defer { first = nil }; return word(first) }
        switch rest[0] {
        case "next" where isPress: return ["action": "next"]
        case "previous" where isPress: return ["action": "previous"]
        case "clear" where isPress:
            guard let l = named(1) else { return ["action": "clearAll"] }
            return l == "all" ? ["action": "clearAll"] : l == "group" ? nil : l.hasPrefix("group/") ? ["action": "clearGroup", "name": String(l.dropFirst(6))] : ["action": "clear", "layer": l]
        case "macro" where isPress, "look" where isPress, "media" where isPress, "audio" where isPress: return named(1).map { ["action": rest[0], "name": $0] }
        case "timer" where isPress: return rest.count > 1 ? (rest.count > 2 ? rest[2...].joined(separator: "/") : word(first)).map { ["action": "timer", "do": rest[1], "name": $0] } : nil
        case "message": 
            if rest.count == 1, let n = word(first) { return ["action": number(values.dropFirst().first) == 0 ? "hideMessage" : "message", "name": n] }
            return rest.count > 1 ? ["action": isPress ? "message" : "hideMessage", "name": rest[1...].joined(separator: "/")] : nil
        case "prop":
            let n = rest.count > 1 ? rest[1...].joined(separator: "/") : word(first), v = rest.count > 1 ? first : values.dropFirst().first
            guard let n else { return nil }
            return ["action": "prop", "name": n].merging(number(v).map { ["on": $0 != 0] } ?? [:]) { a, _ in a }
        case "stage": return ["action": "stageMessage", "text": word(first) ?? ""]
        case "transport":
            guard rest.count == 3 else { return nil }
            if ["seek", "skip"].contains(rest[2]) { return number(first).map { ["action": "transport", "layer": rest[1], "do": rest[2], "seconds": $0] } }
            return isPress ? ["action": "transport", "layer": rest[1], "do": rest[2]] : nil
        case "slide": return number(first).map { ["action": "slideNumber", "number": Int($0.isFinite ? min(1e6, max(-1, $0)) : 0)] }
        case "record": return number(first).map { ["action": "record", "on": $0 != 0] }
        default: return nil
        }
    }
}
