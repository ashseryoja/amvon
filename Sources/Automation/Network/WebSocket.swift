import Foundation
import CryptoKit

/// RFC 6455 framing for the server side: masked frames in, unmasked frames out.
enum WebSocket {
    enum Message: Equatable, Sendable { case text(String), ping(Data), pong, close }
    struct ProtocolError: Error, Equatable { let code: UInt16 }

    static func accept(_ key: String) -> String { Data(Insecure.SHA1.hash(data: Data((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").utf8))).base64EncodedString() }
    static func handshake(_ r: HTTPRequest) throws -> HTTPResponse {
        guard r.method == "GET", r.header("sec-websocket-version") == "13", let key = r.header("sec-websocket-key"), Data(base64Encoded: key)?.count == 16 else { throw HTTPError(status: 400, message: "Bad WebSocket request") }
        return HTTPResponse(status: 101, headers: [("Upgrade", "websocket"), ("Connection", "Upgrade"), ("Sec-WebSocket-Accept", accept(key))])
    }
    static func frame(_ opcode: UInt8, _ payload: Data) -> Data {
        var d = Data([0x80 | opcode])
        switch payload.count {
        case ..<126: d.append(UInt8(payload.count))
        case ..<65536: d.append(126); d.append(contentsOf: [UInt8(payload.count >> 8), UInt8(payload.count & 255)])
        default: d.append(127); d.append(contentsOf: (0..<8).map { UInt8(truncatingIfNeeded: payload.count >> (56 - $0 * 8)) })
        }
        return d + payload
    }
    static func text(_ d: Data) -> Data { frame(1, d) }
    static func close(_ code: UInt16) -> Data { frame(8, Data([UInt8(code >> 8), UInt8(code & 255)])) }

    struct Reader {
        static let maxMessage = 64 << 10
        private var buffer = Data(), partial: Data?
        mutating func append(_ d: Data) { buffer.append(d) }
        mutating func next() throws -> Message? {
            while true {
                let b = [UInt8](buffer.prefix(14))
                guard b.count >= 2 else { return nil }
                let final = b[0] & 0x80 != 0, op = b[0] & 0x0f
                guard b[0] & 0x70 == 0, b[1] & 0x80 != 0 else { throw ProtocolError(code: 1002) } // no extensions; clients must mask
                var length = Int(b[1] & 0x7f), at = 2
                if length == 126 { guard b.count >= 4 else { return nil }; length = Int(b[2]) << 8 | Int(b[3]); at = 4 }
                else if length == 127 {
                    guard b.count >= 10 else { return nil }
                    guard b[2...5].allSatisfy({ $0 == 0 }) else { throw ProtocolError(code: 1009) }
                    length = b[6...9].reduce(0) { $0 << 8 | Int($1) }; at = 10
                }
                if op >= 8, !final || length > 125 { throw ProtocolError(code: 1002) }
                guard length + (partial?.count ?? 0) <= Self.maxMessage else { throw ProtocolError(code: 1009) }
                guard buffer.count >= at + 4 + length else { return nil }
                let mask = [UInt8](buffer.dropFirst(at).prefix(4))
                var payload = Data(buffer.dropFirst(at + 4).prefix(length))
                for i in 0..<length { payload[i] ^= mask[i & 3] }
                buffer = Data(buffer.dropFirst(at + 4 + length))
                switch op {
                case 0: guard partial != nil else { throw ProtocolError(code: 1002) }; partial!.append(payload)
                case 1: guard partial == nil else { throw ProtocolError(code: 1002) }; partial = payload
                case 2: throw ProtocolError(code: 1003)
                case 8: return .close
                case 9: return .ping(payload)
                case 10: return .pong
                default: throw ProtocolError(code: 1002)
                }
                guard final, let whole = partial else { continue }
                partial = nil
                guard let s = String(data: whole, encoding: .utf8) else { throw ProtocolError(code: 1007) }
                return .text(s)
            }
        }
    }
}
