import Foundation

public enum WireError: Error, Equatable { case truncated, badVarint, badField, badWireType(Int) }

/// Lossless protobuf message. Fields keep their order and unknown fields are never dropped,
/// so an untouched message always encodes back to the bytes it was read from.
public struct WireMessage: Equatable, Sendable {
    public enum Value: Equatable, Sendable {
        case varint(UInt64), fixed64(UInt64), bytes(Data), fixed32(UInt32)
    }
    public struct Field: Equatable, Sendable {
        public var number: Int
        public var value: Value
        public init(_ number: Int, _ value: Value) { self.number = number; self.value = value }
    }
    public var fields: [Field]
    public init(_ fields: [Field] = []) { self.fields = fields }

    public init(data: Data) throws {
        let b = [UInt8](data)
        var i = 0
        func varint() throws -> UInt64 {
            var result: UInt64 = 0, shift: UInt64 = 0
            while true {
                guard i < b.count else { throw WireError.truncated }
                let c = b[i]; i += 1
                result |= UInt64(c & 0x7F) << shift
                if c & 0x80 == 0 { return result }
                shift += 7
                if shift > 63 { throw WireError.badVarint }
            }
        }
        func little(_ n: Int) throws -> UInt64 {
            guard b.count - i >= n else { throw WireError.truncated }
            defer { i += n }
            return (0..<n).reduce(0) { $0 | UInt64(b[i + $1]) << UInt64(8 * $1) }
        }
        var out: [Field] = []
        while i < b.count {
            let tag = try varint()
            guard tag >> 3 > 0, tag >> 3 <= 536_870_911 else { throw WireError.badField }
            let number = Int(tag >> 3)
            switch tag & 7 {
            case 0: out.append(Field(number, .varint(try varint())))
            case 1: out.append(Field(number, .fixed64(try little(8))))
            case 5: out.append(Field(number, .fixed32(UInt32(try little(4)))))
            case 2:
                let n = try varint()
                guard n <= UInt64(b.count - i) else { throw WireError.truncated }
                out.append(Field(number, .bytes(Data(b[i..<i + Int(n)]))))
                i += Int(n)
            default: throw WireError.badWireType(Int(tag & 7))
            }
        }
        fields = out
    }

    public func encoded() -> Data {
        var o = Data()
        func varint(_ v: UInt64) {
            var v = v
            while v > 0x7F { o.append(UInt8(v & 0x7F) | 0x80); v >>= 7 }
            o.append(UInt8(v))
        }
        for f in fields {
            let n = UInt64(f.number) << 3
            switch f.value {
            case .varint(let v): varint(n); varint(v)
            case .fixed64(let v): varint(n | 1); withUnsafeBytes(of: v.littleEndian) { o.append(contentsOf: $0) }
            case .fixed32(let v): varint(n | 5); withUnsafeBytes(of: v.littleEndian) { o.append(contentsOf: $0) }
            case .bytes(let d): varint(n | 2); varint(UInt64(d.count)); o.append(d)
            }
        }
        return o
    }
}

// MARK: - Reading
public extension WireMessage {
    func values(_ n: Int) -> [Value] { fields.filter { $0.number == n }.map(\.value) }
    func has(_ n: Int) -> Bool { fields.contains { $0.number == n } }
    func data(_ n: Int) -> Data? { if case .bytes(let d)? = values(n).last { d } else { nil } }
    func string(_ n: Int) -> String? { data(n).flatMap { String(data: $0, encoding: .utf8) } }
    func int(_ n: Int) -> Int? { if case .varint(let v)? = values(n).last { Int(truncatingIfNeeded: v) } else { nil } }
    func bool(_ n: Int) -> Bool { (int(n) ?? 0) != 0 }
    func double(_ n: Int) -> Double? { if case .fixed64(let v)? = values(n).last { Double(bitPattern: v) } else { nil } }
    func float(_ n: Int) -> Float? { if case .fixed32(let v)? = values(n).last { Float(bitPattern: v) } else { nil } }
    func message(_ n: Int) -> WireMessage? { data(n).flatMap { try? WireMessage(data: $0) } }
    func messages(_ n: Int) -> [WireMessage] {
        values(n).compactMap { if case .bytes(let d) = $0 { try? WireMessage(data: d) } else { nil } }
    }
    func at(_ path: Int...) -> WireMessage? {
        var m: WireMessage? = self
        for p in path { m = m?.message(p) }
        return m
    }
}

// MARK: - Writing. Each setter replaces in place, or inserts in field order.
public extension WireMessage {
    mutating func set(_ n: Int, _ value: Value?) {
        guard let value else { fields.removeAll { $0.number == n }; return }
        if let i = fields.lastIndex(where: { $0.number == n }) { fields[i].value = value } else {
            fields.insert(Field(n, value), at: fields.firstIndex { $0.number > n } ?? fields.count)
        }
    }
    mutating func set(_ n: Int, string: String?) { set(n, string.map { .bytes(Data($0.utf8)) }) }
    mutating func set(_ n: Int, int: Int?) { set(n, int.map { .varint(UInt64(bitPattern: Int64($0))) }) }
    mutating func set(_ n: Int, bool: Bool) { set(n, bool ? .varint(1) : nil) }
    mutating func set(_ n: Int, double: Double?) { set(n, double.map { .fixed64($0.bitPattern) }) }
    mutating func set(_ n: Int, float: Float?) { set(n, float.map { .fixed32($0.bitPattern) }) }
    mutating func set(_ n: Int, message: WireMessage?) { set(n, message.map { .bytes($0.encoded()) }) }
    /// Replaces every occurrence of a repeated field, keeping its position in the message.
    mutating func set(_ n: Int, messages: [WireMessage]) {
        let i = fields.firstIndex { $0.number == n } ?? fields.firstIndex { $0.number > n } ?? fields.count
        fields.removeAll { $0.number == n }
        fields.insert(contentsOf: messages.map { Field(n, .bytes($0.encoded())) }, at: i)
    }
    /// Edits a nested message along a path, creating missing levels.
    mutating func edit(_ path: [Int], _ change: (inout WireMessage) -> Void) {
        guard let first = path.first else { change(&self); return }
        var child = message(first) ?? WireMessage()
        child.edit(Array(path.dropFirst()), change)
        set(first, message: child)
    }
}
