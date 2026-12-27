import Foundation

struct HTTPRequest: Equatable, Sendable {
    var method: String; var path: String; var query: [String: String] = [:]; var headers: [String: String] = [:]; var body = Data()
    func header(_ name: String) -> String? { headers[name.lowercased()] }
    /// Path pieces, percent-decoded one by one so an encoded slash cannot add a level.
    var segments: [String] { path.split(separator: "/").map { $0.removingPercentEncoding ?? String($0) } }
    var cookies: [String: String] {
        Dictionary((header("cookie") ?? "").split(separator: ";").compactMap { p in
            let kv = p.split(separator: "=", maxSplits: 1).map { $0.trimmingCharacters(in: .whitespaces) }
            return kv.count == 2 ? (kv[0], kv[1]) : nil
        }, uniquingKeysWith: { a, _ in a })
    }
    var keepsAlive: Bool { header("connection")?.lowercased().contains("close") != true }
    var wantsWebSocket: Bool { header("upgrade")?.lowercased() == "websocket" && header("connection")?.lowercased().contains("upgrade") == true }
}

struct HTTPResponse: Sendable {
    var status: Int; var headers: [(String, String)] = []; var body = Data(); var closes = false
    static let reasons = [101: "Switching Protocols", 200: "OK", 204: "No Content", 304: "Not Modified", 400: "Bad Request", 401: "Unauthorized", 403: "Forbidden", 404: "Not Found", 405: "Method Not Allowed", 408: "Request Timeout", 409: "Conflict", 413: "Content Too Large", 414: "URI Too Long", 415: "Unsupported Media Type", 421: "Misdirected Request", 429: "Too Many Requests", 431: "Request Header Fields Too Large", 501: "Not Implemented", 503: "Service Unavailable", 505: "HTTP Version Not Supported"]

    static func json(_ value: Any, status: Int = 200) -> HTTPResponse {
        HTTPResponse(status: status, headers: [("Content-Type", "application/json; charset=utf-8")], body: (try? JSONSerialization.data(withJSONObject: value, options: [.sortedKeys, .withoutEscapingSlashes])) ?? Data("{}".utf8))
    }
    static func error(_ status: Int, _ message: String, closes: Bool = false) -> HTTPResponse {
        var r = json(["error": message], status: status); r.closes = closes; return r
    }
    static func text(_ s: String, type: String) -> HTTPResponse { HTTPResponse(status: 200, headers: [("Content-Type", type + "; charset=utf-8")], body: Data(s.utf8)) }

    func encoded(head: Bool = false) -> Data {
        var s = "HTTP/1.1 \(status) \(Self.reasons[status] ?? "Status")\r\n"
        for (k, v) in headers { s += "\(k): \(v)\r\n" }
        if status != 101, status != 204, status != 304 { s += "Content-Length: \(body.count)\r\n" }
        if status != 101 { s += "Connection: \(closes ? "close" : "keep-alive")\r\n" }
        return Data((s + "\r\n").utf8) + (head ? Data() : body)
    }
}

struct HTTPError: Error, Equatable { let status: Int, message: String }

/// Reads HTTP/1.1 requests from a stream. Anything ambiguous is refused, because two readings of one request are how checks get bypassed.
struct HTTPParser {
    static let maxHeader = 16 << 10, maxBody = 64 << 10, maxTarget = 2 << 10, maxFields = 64
    private(set) var buffer = Data()
    var isEmpty: Bool { buffer.isEmpty }
    mutating func append(_ d: Data) { buffer.append(d) }
    /// Bytes that came after the last request, for example the first WebSocket frames.
    mutating func takeRest() -> Data { defer { buffer = Data() }; return buffer }

    mutating func next() throws -> HTTPRequest? {
        guard let end = buffer.range(of: Data("\r\n\r\n".utf8)) else {
            if buffer.count > Self.maxHeader { throw HTTPError(status: 431, message: "Request headers are too large") }
            return nil
        }
        let headLength = end.lowerBound - buffer.startIndex
        guard headLength <= Self.maxHeader else { throw HTTPError(status: 431, message: "Request headers are too large") }
        guard let head = String(data: buffer[buffer.startIndex..<end.lowerBound], encoding: .utf8) else { throw bad("Headers are not valid text") }
        var lines = head.components(separatedBy: "\r\n")
        guard !head.unicodeScalars.contains(where: { $0.value == 0 }), !lines.contains(where: { $0.contains("\n") || $0.contains("\r") }) else { throw bad("Bad line ending") }
        let first = lines.removeFirst().split(separator: " ", omittingEmptySubsequences: false).map(String.init)
        guard first.count == 3, !first[0].isEmpty, first[0].allSatisfy({ $0.isASCII && $0.isUppercase }) else { throw bad("Bad request line") }
        guard first[2] == "HTTP/1.1" || first[2] == "HTTP/1.0" else { throw HTTPError(status: 505, message: "Use HTTP/1.1") }
        guard first[1].utf8.count <= Self.maxTarget else { throw HTTPError(status: 414, message: "Address is too long") }
        guard first[1].hasPrefix("/"), !first[1].hasPrefix("//"), first[1].utf8.allSatisfy({ $0 > 0x20 && $0 < 0x7f }) else { throw bad("Bad address") }
        guard lines.count <= Self.maxFields else { throw HTTPError(status: 431, message: "Too many headers") }

        var headers: [String: String] = [:]
        let nameCharacters = Set("abcdefghijklmnopqrstuvwxyz0123456789-_.!#$%&'*+^`|~")
        for l in lines {
            guard let c = l.firstIndex(of: ":") else { throw bad("Bad header") }
            let name = l[..<c].lowercased(), value = l[l.index(after: c)...].trimmingCharacters(in: .whitespaces)
            guard !name.isEmpty, name.allSatisfy(nameCharacters.contains) else { throw bad("Bad header name") }
            if let old = headers[name] {
                guard !["host", "content-length", "origin", "authorization", "transfer-encoding", "cookie"].contains(name) else { throw bad("Repeated header") }
                headers[name] = old + ", " + value
            } else { headers[name] = value }
        }
        guard headers["transfer-encoding"] == nil else { throw HTTPError(status: 501, message: "Send Content-Length instead of chunks") }
        var length = 0
        if let s = headers["content-length"] {
            guard !s.isEmpty, s.utf8.allSatisfy({ (48...57).contains($0) }) else { throw bad("Bad Content-Length") }
            guard let n = Int(s), n <= Self.maxBody else { throw HTTPError(status: 413, message: "Request is too large") }
            length = n
        }
        guard buffer.distance(from: end.upperBound, to: buffer.endIndex) >= length else { return nil }
        let bodyEnd = buffer.index(end.upperBound, offsetBy: length)
        let parts = first[1].split(separator: "?", maxSplits: 1, omittingEmptySubsequences: false)
        var query: [String: String] = [:]
        if parts.count == 2 {
            for p in parts[1].split(separator: "&").prefix(32) {
                let kv = p.split(separator: "=", maxSplits: 1, omittingEmptySubsequences: false).map { $0.replacingOccurrences(of: "+", with: " ").removingPercentEncoding ?? "" }
                query[kv[0]] = kv.count == 2 ? kv[1] : ""
            }
        }
        let r = HTTPRequest(method: first[0], path: String(parts[0]), query: query, headers: headers, body: Data(buffer[end.upperBound..<bodyEnd]))
        buffer = Data(buffer[bodyEnd...])
        return r
    }
    private func bad(_ m: String) -> HTTPError { HTTPError(status: 400, message: m) }
}
