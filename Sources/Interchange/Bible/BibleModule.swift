import Foundation
import SQLite3

/// Bible modules made for ProPresenter: `bible.db3` (SQLite) with `rvmetadata.xml` next to it.
/// The file is not trusted: a copy is opened read-only, with limits on size, time and types.
enum BibleModule {
    enum Failure: LocalizedError, Equatable {
        case locked(String), damaged(String), several(String)
        var errorDescription: String? {
            switch self {
            case .locked(let n): "“\(n)” is protected or damaged. Amvon opens modules you made yourself, not those installed by ProPresenter."
            case .damaged(let n): "The Bible module “\(n)” is damaged or incomplete, so it was not added."
            case .several(let n): "“\(n)” holds several Bible modules. Choose one of them."
            }
        }
    }
    static let fileExtension = "db3", metadataName = "rvmetadata.xml"
    static let seconds = 60.0, rowLimit = 200_000, textLimit = 64 << 10

    /// The module a folder holds. Nil if there is none.
    static func inside(_ folder: URL) throws -> URL? {
        let all = ((try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil, options: .skipsHiddenFiles)) ?? []).filter { $0.pathExtension.lowercased() == fileExtension }
        if let u = all.first(where: { $0.lastPathComponent.lowercased() == "bible.db3" }) { return u }
        if all.count > 1 { throw Failure.several(folder.lastPathComponent) }
        return all.first
    }
    static func read(_ db: URL) throws -> Bible {
        let title = db.deletingPathExtension().lastPathComponent, folder = db.deletingLastPathComponent()
        guard (try db.resourceValues(forKeys: [.fileSizeKey])).fileSize ?? 0 <= BibleFile.limit else { throw BibleError.tooLarge(db.lastPathComponent) }
        let meta = folder.appendingPathComponent(metadataName), small = ((try? meta.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? .max) <= 1 << 20
        return try read(metadata: small ? try? Data(contentsOf: meta) : nil, name: title.lowercased() == "bible" ? folder.lastPathComponent : title) { try FileManager.default.copyItem(at: db, to: $0) }
    }
    static func read(_ d: Data, metadata: Data?, name: String) throws -> Bible { try read(metadata: metadata, name: name) { try d.write(to: $0) } }

    private static func read(metadata: Data?, name: String, place: (URL) throws -> Void) throws -> Bible {
        let temp = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-module-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: temp, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: temp) }
        let u = temp.appendingPathComponent("bible.db3")
        try place(u)
        let f = try FileHandle(forReadingFrom: u), head = try f.read(upToCount: 16); try f.close()
        guard head == Data("SQLite format 3\0".utf8) else { throw Failure.locked(name) }
        var b = try Database(u, name).bible()
        b.name = name
        // The licence is not reliable, and `abbreviation` only names the slot in ProPresenter: both are left out.
        if let m = metadata, let x = try? XMLNode.parse(m) {
            func field(_ k: String) -> String { String(BibleCollector.clean(x.first(k)?.text ?? "").prefix(120)) }
            if !field("name").isEmpty { b.name = field("name") }
            b.abbreviation = field("displayAbbreviation")
        }
        return b
    }

    private final class Database {
        private var db: OpaquePointer?
        private let name: String, end = Date().addingTimeInterval(BibleModule.seconds)
        private var stopped: Bool { Task.isCancelled || Date() > end }

        init(_ u: URL, _ name: String) throws {
            self.name = name
            guard sqlite3_open_v2(u.absoluteString + "?immutable=1", &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_FULLMUTEX, nil) == SQLITE_OK else { throw Failure.damaged(name) }
            for (k, v) in [(SQLITE_LIMIT_LENGTH, 1 << 20), (SQLITE_LIMIT_SQL_LENGTH, 100_000), (SQLITE_LIMIT_COLUMN, 100), (SQLITE_LIMIT_ATTACHED, 0), (SQLITE_LIMIT_WORKER_THREADS, 0)] { sqlite3_limit(db, k, Int32(v)) }
            sqlite3_progress_handler(db, 20_000, { Unmanaged<Database>.fromOpaque($0!).takeUnretainedValue().stopped ? 1 : 0 }, Unmanaged.passUnretained(self).toOpaque())
            for p in ["query_only=ON", "trusted_schema=OFF", "cell_size_check=ON", "mmap_size=0"] { sqlite3_exec(db, "PRAGMA \(p)", nil, nil, nil) }
        }
        deinit { sqlite3_close_v2(db) }

        struct Row {
            let st: OpaquePointer, name: String
            func int(_ i: Int32) throws -> Int {
                guard sqlite3_column_type(st, i) == SQLITE_INTEGER, case let v = sqlite3_column_int64(st, i), (0...1_000_000_000).contains(v) else { throw Failure.damaged(name) }
                return Int(v)
            }
            func text(_ i: Int32) throws -> String {
                if sqlite3_column_type(st, i) == SQLITE_NULL { return "" }
                guard sqlite3_column_type(st, i) == SQLITE_TEXT, let p = sqlite3_column_text(st, i), case let n = Int(sqlite3_column_bytes(st, i)), n <= textLimit, let s = String(data: Data(bytes: p, count: n), encoding: .utf8) else { throw Failure.damaged(name) }
                return s
            }
        }
        private func rows(_ sql: String, _ each: (Row) throws -> Void) throws {
            var st: OpaquePointer?
            guard sqlite3_prepare_v2(db, sql, -1, &st, nil) == SQLITE_OK, let st else { throw Failure.damaged(name) }
            defer { sqlite3_finalize(st) }
            var n = 0
            while true {
                switch sqlite3_step(st) {
                case SQLITE_DONE: return
                case SQLITE_ROW: n += 1; guard n <= rowLimit else { throw BibleError.tooLarge(name) }; try each(Row(st: st, name: name))
                case SQLITE_INTERRUPT where Task.isCancelled: throw CancellationError()
                default: throw Failure.damaged(name)
                }
            }
        }
        func bible() throws -> Bible {
            // Real tables only: a view or a virtual table could run anything it likes.
            var tables: Set<String> = []
            try rows("SELECT name FROM sqlite_master WHERE type='table' AND sql NOT LIKE 'CREATE VIRTUAL%'") { tables.insert(try $0.text(0).lowercased()) }
            let sql: (String, String, String)
            if tables.isSuperset(of: ["books", "chapters", "verses"]) { sql = ("SELECT pk, book_name FROM books", "SELECT pk, book_id, chapter_num FROM chapters", "SELECT chapter_id, verse_num, content FROM verses ORDER BY pk") }
            else if tables.isSuperset(of: ["zbook", "zchapter", "zverse"]) { sql = ("SELECT Z_PK, ZBOOK_NAME FROM ZBOOK", "SELECT Z_PK, ZTOBOOK, ZCHAPTER_NUMBER FROM ZCHAPTER", "SELECT ZTOCHAPTER, ZVERSE_NUMBER, ZVERSE_CONTENT FROM ZVERSE ORDER BY Z_PK") }
            else { throw BibleError.unknown(name) }

            var books: [Int: String] = [:], chapters: [Int: (book: String, number: Int)] = [:], seen: Set<[Int]> = [], out = BibleCollector(), names: [Int: String] = [:]
            try rows(sql.0) { r in let k = try r.int(0); guard let b = BibleBook.number(k) else { throw Failure.damaged(name) }; books[k] = b.code; names[k] = try r.text(1) }
            for k in books.keys.sorted() { out.name(books[k]!, names[k] ?? "") }
            try rows(sql.1) { r in
                let b = try r.int(1), n = try r.int(2)
                guard let code = books[b], (1...200).contains(n), seen.insert([b, n]).inserted else { throw Failure.damaged(name) }
                chapters[try r.int(0)] = (code, n)
            }
            seen = []
            try rows(sql.2) { r in
                let c = try r.int(0), v = try r.int(1)
                guard let at = chapters[c], (0...300).contains(v), seen.insert([c, v]).inserted else { throw Failure.damaged(name) }
                out.add(at.book, at.number, v, try r.text(2)) // a verse left empty by the translation is not kept
            }
            return Bible(name: name, books: out.books)
        }
    }
}
