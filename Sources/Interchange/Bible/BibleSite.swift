import Foundation

public enum SiteError: LocalizedError, Equatable {
    case address, notSecure, unreachable(String), tooLarge, notABible(String), incomplete(String)
    public var errorDescription: String? {
        switch self {
        case .address: "This is not a website address."
        case .notSecure: "Only https:// addresses are used, so nobody can change the text on the way."
        case .unreachable(let why): "The website could not be read. \(why)"
        case .tooLarge: "The website sent more than a Bible text can be, so the download was stopped."
        case .notABible(let host): "No Bible text was found at \(host)."
        case .incomplete(let what): "The download is not complete: \(what). Nothing was changed."
        }
    }
}

/// The text of a Bible website: the text it was published with, and what readers have corrected since.
public struct SiteText: Sendable, Equatable {
    public var bible: Bible, published: Bible
    /// Records of corrections that make no sense. The website leaves them out too.
    public var ignored = 0
}

/// Reads the text of a website like bible-propresenter.vercel.app. GET requests only: nothing is written, nobody signs in, nothing about the user is sent.
public struct BibleSite: Sendable {
    public struct Answer: Sendable { public var status: Int, data: Data; public init(_ status: Int, _ data: Data) { self.status = status; self.data = data } }
    /// An address and the most bytes to accept.
    public typealias Get = @Sendable (URL, Int) async throws -> Answer
    public static let home = "https://bible-propresenter.vercel.app"
    private static let project = "bible-propresenter"

    public let address: URL
    private let get: Get
    public init(_ typed: String, get: Get? = nil) throws {
        address = try Self.address(typed); self.get = get ?? { try await WebReader.shared.get($0, limit: $1) }
    }
    static func address(_ typed: String) throws -> URL {
        let t = typed.trimmingCharacters(in: .whitespacesAndNewlines)
        guard var c = URLComponents(string: t.contains("://") ? t : "https://" + t), let host = c.host, host.contains("."), c.user == nil, c.password == nil else { throw SiteError.address }
        guard c.scheme?.lowercased() == "https" else { throw SiteError.notSecure }
        c.query = nil; c.fragment = nil
        if c.path.hasSuffix("/index.html") { c.path.removeLast(10) }
        if !c.path.hasSuffix("/") { c.path += "/" }
        guard let u = c.url else { throw SiteError.address }
        return u
    }
    public var host: String { address.host ?? address.absoluteString }

    // MARK: The whole download
    struct Index: Decodable { struct Book: Decodable { var i: Int, hy: String?, ru: String?, vs: [Int] }; var books: [Book] }
    /// Either everything arrives and makes sense, or an error is thrown.
    public func fetch(progress: @escaping @Sendable (Progress) -> Void = { _ in }) async throws -> SiteText {
        let end = Date().addingTimeInterval(300)
        progress(Progress("Looking at \(host)"))
        let page = String(decoding: try await file("", limit: 2 << 20), as: UTF8.self)
        let index = try Self.index(try await file("data/index.js", limit: 1 << 20), host: host)
        // Chapters, a few files at a time.
        var texts: [Int: [[String]]] = [:]
        progress(Progress("Reading the books", 0, index.books.count))
        try await withThrowingTaskGroup(of: (Int, [[String]]).self) { g in
            var waiting = index.books[...]
            func next() { if let b = waiting.popFirst() { g.addTask { (b.i, try Self.chapters(try await file(String(format: "data/json/b%02d.json", b.i), limit: 5 << 20), b)) } } }
            for _ in 0..<6 { next() }
            while let (i, c) = try await g.next() {
                guard Date() < end else { throw SiteError.unreachable("It answers too slowly.") }
                texts[i] = c; next(); progress(Progress("Reading the books", texts.count, index.books.count))
            }
        }
        var published = Bible(name: Self.title(page) ?? host)
        if address.absoluteString == Self.home + "/" { published.name = "Armenian Bible"; published.abbreviation = "ARM" }
        published.books = index.books.map { b in Bible.Book(code: BibleBook.number(b.i)!.code, name: BibleCollector.clean(b.hy ?? b.ru ?? ""), chapters: texts[b.i]!.map { $0.enumerated().map { .init($0 + 1, $1) } }) }
        published = BibleFile.finished(published)
        var out = SiteText(bible: published, published: published)
        guard let id = Self.project(page) ?? (address.absoluteString == Self.home + "/" ? Self.project : nil) else { return out }
        progress(Progress("Reading corrections"))
        try await corrections(id, &out)
        return out
    }
    private func file(_ path: String, limit: Int) async throws -> Data {
        let a = try await get(URL(string: path, relativeTo: address)?.absoluteURL ?? address, limit)
        guard a.status != 404 else { throw path.isEmpty || path.hasSuffix("index.js") ? SiteError.notABible(host) : SiteError.incomplete("\(path) is missing") }
        guard a.status == 200 else { throw SiteError.unreachable("It answered with error \(a.status).") }
        return a.data
    }

    // MARK: Files of the website
    /// The JSON inside `…AB.index={…};`. The script is never run.
    static func index(_ d: Data, host: String = "") throws -> Index {
        guard let s = String(data: d, encoding: .utf8), let at = s.range(of: "AB.index", options: .backwards), let from = s[at.upperBound...].firstIndex(of: "{"), s[at.upperBound..<from].allSatisfy({ $0 == "=" || $0.isWhitespace }) else { throw SiteError.notABible(host) }
        var depth = 0, quoted = false, escaped = false, end: String.UTF8View.Index?
        for i in s.utf8.indices[from...] {
            let c = s.utf8[i]
            if quoted { if escaped { escaped = false } else if c == 92 { escaped = true } else if c == 34 { quoted = false }; continue }
            if c == 34 { quoted = true } else if c == 123 { depth += 1 } else if c == 125 { depth -= 1; if depth == 0 { end = s.utf8.index(after: i); break } }
        }
        guard let end, var x = try? JSONDecoder().decode(Index.self, from: Data(s[from..<end].utf8)) else { throw SiteError.notABible(host) }
        x.books.sort { $0.i < $1.i }
        guard x.books.map(\.i) == Array(1...66) else { throw SiteError.incomplete("the website lists \(x.books.count) books instead of 66") }
        guard x.books.allSatisfy({ (1...150).contains($0.vs.count) && $0.vs.allSatisfy { (1...250).contains($0) } }) else { throw SiteError.incomplete("the list of chapters is damaged") }
        return x
    }
    static func chapters(_ d: Data, _ b: Index.Book) throws -> [[String]] {
        let name = BibleBook.number(b.i)?.english[0] ?? "\(b.i)"
        guard let c = try? JSONDecoder().decode([[String]].self, from: d) else { throw SiteError.incomplete("\(name) is damaged") }
        let clean = c.map { $0.map(BibleCollector.clean) }
        guard clean.count == b.vs.count else { throw SiteError.incomplete("\(name) has \(clean.count) chapters instead of \(b.vs.count)") }
        for (i, v) in clean.enumerated() { guard v.count == b.vs[i], !v.contains(where: { $0.isEmpty || $0.count > 5000 }) else { throw SiteError.incomplete("verses are missing in \(name) \(i + 1)") } }
        return clean
    }
    /// `projectId` of the `firebase` block, if the website shares corrections.
    static func project(_ page: String) -> String? {
        guard let at = page.range(of: "firebase\\s*:\\s*\\{", options: .regularExpression), let r = page[at.upperBound...].prefix(3000).range(of: "projectId[\"']?\\s*:\\s*[\"'][a-z][a-z0-9-]{3,40}[\"']", options: .regularExpression) else { return nil }
        return page[r].dropLast().components(separatedBy: CharacterSet(charactersIn: "\"'")).last
    }
    static func title(_ page: String) -> String? {
        guard let r = page.range(of: "<title>[^<]{1,200}", options: [.regularExpression, .caseInsensitive]) else { return nil }
        let t = BibleCollector.clean(String(page[r].dropFirst(7))); return t.isEmpty || t.contains("&") ? nil : String(t.prefix(80))
    }

    // MARK: Corrections of readers, kept in a public database
    private struct Page: Decodable {
        struct Value: Decodable { struct List: Decodable { var values: [Value]? }; struct Map: Decodable { var fields: [String: Value]? }; var stringValue: String?, arrayValue: List?, mapValue: Map? }
        struct Document: Decodable { var name: String, fields: [String: Value]? }
        var documents: [Document]?, nextPageToken: String?
    }
    private func corrections(_ project: String, _ out: inout SiteText) async throws {
        let base = "https://firestore.googleapis.com/v1/projects/\(project)/databases/(default)/documents/"
        func read(_ path: String, _ query: [(String, String)]) async throws -> Answer {
            var c = URLComponents(string: base + path)!
            var plain = CharacterSet.alphanumerics; plain.insert(charactersIn: "-._~")
            c.percentEncodedQuery = query.map { "\($0)=\($1.addingPercentEncoding(withAllowedCharacters: plain) ?? "")" }.joined(separator: "&")
            return try await get(c.url!, 12 << 20)
        }
        var token: String?, pages = 0
        repeat {
            // Only the verses are asked for: who made a correction is none of our business.
            let a = try await read("chapters", [("pageSize", "300"), ("mask.fieldPaths", "v")] + (token.map { [("pageToken", $0)] } ?? []))
            guard a.status == 200, let p = try? JSONDecoder().decode(Page.self, from: a.data) else { throw SiteError.incomplete("the corrections of readers could not be read") }
            for d in p.documents ?? [] { if !Self.apply(d.name.components(separatedBy: "/").last ?? "", d.fields?["v"]?.arrayValue.map { ($0.values ?? []).map(\.stringValue) }, &out.bible) { out.ignored += 1 } }
            token = p.nextPageToken.flatMap { $0.isEmpty ? nil : $0 }; pages += 1
            guard pages <= 20 else { throw SiteError.tooLarge }
        } while token != nil
        let m = try await read("meta/site", [("mask.fieldPaths", "bookNames")])
        if m.status == 404 { return }
        guard m.status == 200, let d = try? JSONDecoder().decode(Page.Document.self, from: m.data) else { throw SiteError.incomplete("the names of the books could not be read") }
        for (k, v) in d.fields?["bookNames"]?.mapValue?.fields ?? [:] {
            guard let n = Int(k), let code = BibleBook.number(n)?.code, let i = out.bible.books.firstIndex(where: { $0.code == code }), case let t = BibleCollector.clean(v.stringValue ?? ""), (1...80).contains(t.count) else { out.ignored += 1; continue }
            out.bible.books[i].name = t
        }
    }
    /// Puts a corrected chapter over the published one. `verses` nil means the published text is back. False if the record makes no sense.
    static func apply(_ id: String, _ verses: [String?]?, _ b: inout Bible) -> Bool {
        let n = id.components(separatedBy: "_").map { Int($0) }
        guard n.count == 2, let book = n[0], let chapter = n[1], let code = BibleBook.number(book)?.code, let i = b.books.firstIndex(where: { $0.code == code }), b.books[i].chapters.indices.contains(chapter - 1) else { return false }
        guard let verses else { return true }
        let t = verses.compactMap { $0.map(BibleCollector.clean) }
        guard (1...250).contains(t.count), t.count == verses.count, !t.contains(where: { $0.isEmpty || $0.count > 5000 }) else { return false }
        b.books[i].chapters[chapter - 1] = t.enumerated().map { .init($0 + 1, $1) }
        return true
    }
}

/// What differs between two versions of a translation.
public struct BibleChanges: Equatable, Sendable {
    public struct Change: Equatable, Sendable, Identifiable {
        public var book: String, chapter: Int, verse: Int, title: String
        /// Nil where the verse is not in that version.
        public var before: String?, after: String?
        public var id: String { "\(book).\(chapter).\(verse)" }
    }
    public var verses: [Change] = [], names: [Change] = []
    public var isEmpty: Bool { verses.isEmpty && names.isEmpty }
    public var chapters: Int { Set(verses.map { "\($0.book).\($0.chapter)" }).count }

    public init(from a: Bible, to b: Bible) {
        let codes = a.books.map(\.code) + b.books.map(\.code).filter { c in !a.books.contains { $0.code == c } }
        for code in codes {
            let x = a.book(code), y = b.book(code), name = y?.name ?? x?.name ?? code
            if let x, let y, x.name != y.name { names.append(.init(book: code, chapter: 0, verse: 0, title: "Name of the book", before: x.name, after: y.name)) }
            for c in 1...max(1, x?.chapters.count ?? 0, y?.chapters.count ?? 0) {
                let old = x?.chapter(c) ?? [], new = y?.chapter(c) ?? []
                if old == new { continue }
                let o = Dictionary(old.map { ($0.number, $0) }, uniquingKeysWith: { a, _ in a }), n = Dictionary(new.map { ($0.number, $0) }, uniquingKeysWith: { a, _ in a })
                for v in Set(o.keys).union(n.keys).sorted() where o[v] != n[v] { verses.append(.init(book: code, chapter: c, verse: v, title: "\(name) \(c):\(v)", before: o[v]?.text, after: n[v]?.text)) }
            }
        }
    }
}

/// Reads public files: HTTPS and GET only, with limits. Nothing is stored: no cookies, no cache.
final class WebReader: NSObject, URLSessionDataDelegate, @unchecked Sendable {
    static let shared = WebReader()
    private struct Load { let limit: Int, done: CheckedContinuation<BibleSite.Answer, Error>; var data = Data(), status = 0; var failure: Error? }
    private let lock = NSLock()
    private var loads: [Int: Load] = [:], early: Set<Int> = [] // `early`: stopped before anybody waited for them
    private lazy var session: URLSession = {
        let c = URLSessionConfiguration.ephemeral
        c.httpCookieStorage = nil; c.httpShouldSetCookies = false; c.urlCache = nil; c.urlCredentialStorage = nil; c.requestCachePolicy = .reloadIgnoringLocalCacheData
        c.timeoutIntervalForRequest = 20; c.timeoutIntervalForResource = 120
        c.httpAdditionalHeaders = ["User-Agent": "Amvon", "Accept-Language": "en"]
        return URLSession(configuration: c, delegate: self, delegateQueue: nil)
    }()
    func get(_ u: URL, limit: Int) async throws -> BibleSite.Answer {
        guard u.scheme == "https" else { throw SiteError.notSecure }
        let t = lock.withLock { session.dataTask(with: u) }
        return try await withTaskCancellationHandler {
            try await withCheckedThrowingContinuation { c in
                let gone = lock.withLock { () -> Bool in
                    if early.remove(t.taskIdentifier) != nil { return true }
                    loads[t.taskIdentifier] = Load(limit: limit, done: c); return false
                }
                if gone { c.resume(throwing: CancellationError()) } else { t.resume() }
            }
        } onCancel: { t.cancel() }
    }
    func urlSession(_ s: URLSession, dataTask t: URLSessionDataTask, didReceive r: URLResponse, completionHandler: @escaping (URLSession.ResponseDisposition) -> Void) {
        let ok = lock.withLock { () -> Bool in
            guard let l = loads[t.taskIdentifier] else { return false }
            loads[t.taskIdentifier]!.status = (r as? HTTPURLResponse)?.statusCode ?? 0
            if r.expectedContentLength > Int64(l.limit) { loads[t.taskIdentifier]!.failure = SiteError.tooLarge; return false }
            return true
        }
        completionHandler(ok ? .allow : .cancel)
    }
    func urlSession(_ s: URLSession, dataTask t: URLSessionDataTask, didReceive d: Data) {
        let tooMuch = lock.withLock { () -> Bool in
            guard let l = loads[t.taskIdentifier] else { return true }
            if l.data.count + d.count > l.limit { loads[t.taskIdentifier]!.failure = SiteError.tooLarge; return true }
            loads[t.taskIdentifier]!.data.append(d); return false
        }
        if tooMuch { t.cancel() }
    }
    func urlSession(_ s: URLSession, task: URLSessionTask, willPerformHTTPRedirection r: HTTPURLResponse, newRequest q: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
        guard q.url?.scheme == "https" else { lock.withLock { loads[task.taskIdentifier]?.failure = SiteError.notSecure }; task.cancel(); return completionHandler(nil) }
        completionHandler(q)
    }
    func urlSession(_ s: URLSession, task: URLSessionTask, didCompleteWithError e: Error?) {
        let found = lock.withLock { () -> Load? in
            let l = loads.removeValue(forKey: task.taskIdentifier); if l == nil { early.insert(task.taskIdentifier) }; return l
        }
        guard let l = found else { return }
        if let f = l.failure { l.done.resume(throwing: f) } else if let e { l.done.resume(throwing: (e as? URLError)?.code == .cancelled ? CancellationError() : SiteError.unreachable(e.localizedDescription)) } else { l.done.resume(returning: .init(l.status, l.data)) }
    }
}
