import Core
import Foundation
import SQLite3
import Testing
@testable import Interchange

/// A module as ProPresenter keeps it, with made-up sentences.
enum FakeModule {
    static let tables = "CREATE TABLE books(pk INTEGER PRIMARY KEY, book_name VARCHAR); CREATE TABLE chapters(pk INTEGER PRIMARY KEY, book_id INTEGER, chapter_num INTEGER); CREATE TABLE verses(pk INTEGER PRIMARY KEY, chapter_id INTEGER, verse_num INTEGER, content VARCHAR);"
    static let rows = "INSERT INTO books VALUES(42,'Garden'),(50,NULL); INSERT INTO chapters VALUES(1,42,1),(2,42,2),(3,50,1); INSERT INTO verses VALUES(1,1,1,'The gate  is open.'),(2,1,2,'A bird sings.'),(3,2,1,'Rain fell'),(4,3,1,'It''s \"warm\"'),(5,3,2,'');"
    static let meta = "<?xml version=\"1.0\"?><RVBibleMetdata><name>Garden &amp; River</name><abbreviation>ACV</abbreviation><displayAbbreviation>GR</displayAbbreviation><license>Public Domain</license></RVBibleMetdata>"
    @discardableResult static func write(_ u: URL, _ sql: String = tables + rows) throws -> URL {
        try FileManager.default.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true)
        var db: OpaquePointer?; #expect(sqlite3_open(u.path, &db) == SQLITE_OK); #expect(sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK, "\(String(cString: sqlite3_errmsg(db)))"); sqlite3_close(db); return u
    }
}
@Suite struct BibleModules {
    @Test func folderFileAndArchive() throws {
        let s = try Scratch(), db = try FakeModule.write(s("Mine/bible.db3")); try s.write("Mine/rvmetadata.xml", FakeModule.meta)
        let before = try Data(contentsOf: db), b = try BibleFile.read(db)
        #expect(b.name == "Garden & River" && b.abbreviation == "GR"); #expect(b.books.map(\.code) == ["LUK", "PHP"]); #expect(b.books.map(\.name) == ["Garden", "Philippians"])
        #expect(b.books[0].chapters == [[.init(1, "The gate is open."), .init(2, "A bird sings.")], [.init(1, "Rain fell")]]); #expect(b.books[1].chapters == [[.init(1, "It's \"warm\"")]])
        #expect(try BibleFile.read(s("Mine")) == b); #expect(try Data(contentsOf: db) == before); #expect(try FileManager.default.contentsOfDirectory(atPath: s("Mine").path).sorted() == ["bible.db3", "rvmetadata.xml"])
        let z = try zipped(s, [("Text/README.txt", Data("x".utf8)), ("Text/bible.db3", before), ("Text/rvmetadata.xml", Data(FakeModule.meta.utf8))], "module.zip")
        #expect(try BibleFile.read(z) == b); #expect(FileImporter.kind(z) == .bible && FileImporter.kind(db) == .bible); #expect(FileImporter.expand([s("Mine")]).map(\.lastPathComponent) == ["bible.db3"])
        // Without its description the module is called like its folder.
        #expect(try BibleFile.read(FakeModule.write(s("Other text/bible.db3"))).name == "Other text")
    }
    @Test func theOtherTables() throws {
        let s = try Scratch()
        let b = try BibleFile.read(FakeModule.write(s("z.db3"), "CREATE TABLE ZBOOK(Z_PK INTEGER PRIMARY KEY, ZBOOK_NAME VARCHAR); CREATE TABLE ZCHAPTER(Z_PK INTEGER PRIMARY KEY, ZCHAPTER_NUMBER INTEGER, ZTOBOOK INTEGER); CREATE TABLE ZVERSE(Z_PK INTEGER PRIMARY KEY, ZVERSE_NUMBER INTEGER, ZTOCHAPTER INTEGER, ZVERSE_CONTENT VARCHAR); INSERT INTO ZBOOK VALUES(1,'First'); INSERT INTO ZCHAPTER VALUES(7,1,1); INSERT INTO ZVERSE VALUES(1,1,7,'One'),(2,2,7,'Two');"))
        #expect(b.name == "z" && b.books == [.init(code: "GEN", name: "First", chapters: [[.init(1, "One"), .init(2, "Two")]])])
    }
    @Test func damagedAndHostile() throws {
        let s = try Scratch(), t = FakeModule.tables
        func fails(_ n: String, _ sql: String) { #expect(throws: BibleModule.Failure.damaged(n), "\(n)") { try BibleFile.read(FakeModule.write(s("\(n).db3"), sql)) } }
        fails("orphans", t + "INSERT INTO books VALUES(1,'A'); INSERT INTO chapters VALUES(1,2,1);"); fails("verse", t + "INSERT INTO verses VALUES(1,9,1,'x');"); fails("book", t + "INSERT INTO books VALUES(67,'A');")
        fails("types", t + "INSERT INTO books VALUES(1,'A'); INSERT INTO chapters VALUES(1,1,'one');"); fails("blob", t + "INSERT INTO books VALUES(1,x'FF00');"); fails("twice", t + "INSERT INTO books VALUES(1,'A'); INSERT INTO chapters VALUES(1,1,1),(2,1,1);")
        fails("negative", t + "INSERT INTO books VALUES(1,'A'); INSERT INTO chapters VALUES(1,1,-4);"); fails("long", t + "INSERT INTO books VALUES(1, hex(zeroblob(40000)));")
        // A view in the place of a table is not read, whatever it would do.
        #expect(throws: BibleError.unknown("view")) { try BibleFile.read(FakeModule.write(s("view.db3"), "CREATE VIEW books AS WITH RECURSIVE n(pk) AS (SELECT 1 UNION ALL SELECT pk+1 FROM n) SELECT pk, 'x' AS book_name FROM n; CREATE TABLE chapters(pk); CREATE TABLE verses(pk);")) }
        #expect(throws: BibleError.empty("empty.db3")) { let b = try BibleFile.read(FakeModule.write(s("empty.db3"), t)); guard b.verseCount > 0 else { throw BibleError.empty("empty.db3") } }
        try s.write("locked.db3", Data((0..<4096).map { UInt8(truncatingIfNeeded: $0 &* 37) })); #expect(throws: BibleModule.Failure.locked("locked")) { try BibleFile.read(s("locked.db3")) }
        var cut = try Data(contentsOf: FakeModule.write(s("whole.db3"), t + "INSERT INTO books VALUES(1,'A'); INSERT INTO chapters VALUES(1,1,1);" + (1...250).map { "INSERT INTO verses VALUES(\($0),1,\($0),'\(String(repeating: "word ", count: 30))');" }.joined()))
        cut.replaceSubrange(8192..<(cut.count - 4096), with: Data(repeating: 0x5A, count: cut.count - 12288)); try s.write("cut.db3", cut); #expect(throws: BibleModule.Failure.damaged("cut")) { try BibleFile.read(s("cut.db3")) }
        try FakeModule.write(s("Two/a.db3")); try FakeModule.write(s("Two/b.db3")); #expect(throws: BibleModule.Failure.several("Two")) { try BibleFile.read(s("Two")) }
    }
}

/// A website held in memory.
struct FakeSite: Sendable {
    var files: [String: Data] = [:]
    static let database = "firestore.googleapis.com/v1/projects/garden-project/databases/(default)/documents/"
    init(address: String = "garden.example/") {
        let books = (1...66).map { i in (i, i == 19 ? [2, 3] : [2]) }
        files[address] = Data("<html><title>Garden Text</title><script>window.AB = { config: { firebase: { app: { apiKey: 'x', projectId: 'garden-project' } } } };</script>".utf8)
        files[address + "data/index.js"] = Data(("window.AB=window.AB||{};AB.index={\"version\":\"a}\\\"b\",\"books\":[" + books.map { "{\"i\":\($0.0),\"hy\":\"Book \($0.0)\",\"ru\":\"Книга\",\"ab\":\"К\",\"ot\":1,\"vs\":\($0.1)}" }.joined(separator: ",") + "],\"notes\":{}};\n").utf8)
        for (i, v) in books { files[address + String(format: "data/json/b%02d.json", i)] = try! JSONEncoder().encode(v.enumerated().map { c, n in (1...n).map { "Book \(i) chapter \(c + 1) line \($0)" } }) }
        files[Self.database + "chapters"] = Data("{}".utf8)
    }
    static func record(_ id: String, _ v: [String]?) -> String {
        let value = v.map { "{\"arrayValue\":{\"values\":[" + $0.map { "{\"stringValue\":\"\($0)\"}" }.joined(separator: ",") + "]}}" } ?? "{\"nullValue\":null}"
        return "{\"name\":\"projects/garden-project/databases/(default)/documents/chapters/\(id)\",\"fields\":{\"v\":\(value)}}"
    }
    mutating func correct(_ records: [String], page: String = "", next: String? = nil) { files[Self.database + "chapters" + page] = Data(("{\"documents\":[" + records.joined(separator: ",") + "]" + (next.map { ",\"nextPageToken\":\"\($0)\"" } ?? "") + "}").utf8) }
    var get: BibleSite.Get {
        let files = files
        return { u, limit in
            #expect(u.scheme == "https"); let q = URLComponents(url: u, resolvingAgainstBaseURL: true)!.queryItems ?? []
            if u.host == "firestore.googleapis.com" { #expect(q.contains { $0.name == "mask.fieldPaths" }) } // names of readers are never asked for
            let key = "\(u.host!)\(u.path)" + (q.first { $0.name == "pageToken" }.map { "#" + $0.value! } ?? "")
            guard let d = files[key] ?? files[key + "/"] else { return .init(404, Data()) }
            guard d.count <= limit else { throw SiteError.tooLarge }
            return .init(200, d)
        }
    }
}
@Suite struct BibleSites {
    private func fetch(_ f: FakeSite, _ address: String = "garden.example") async throws -> SiteText { try await BibleSite(address, get: f.get).fetch() }
    @Test func publishedText() async throws {
        let t = try await fetch(FakeSite()); #expect(t.bible == t.published && t.ignored == 0); #expect(t.bible.name == "Garden Text"); #expect(t.bible.books.count == 66 && t.bible.verseCount == 65 * 2 + 5)
        #expect(t.bible.books[18].code == "PSA" && t.bible.books[18].name == "Book 19"); #expect(t.bible.books[18].chapter(2)[2] == .init(3, "Book 19 chapter 2 line 3"))
    }
    @Test func corrections() async throws {
        var f = FakeSite()
        f.correct([FakeSite.record("19_2", ["New  first", "Book 19 chapter 2 line 2", "Book 19 chapter 2 line 3"]), FakeSite.record("1_1", nil)], next: "a+b/c=")
        f.correct([FakeSite.record("42_1", ["Only one"]), FakeSite.record("42_9", ["No such chapter"]), FakeSite.record("67_1", ["x"]), FakeSite.record("40_1", ["ok", " "]), FakeSite.record("odd", ["x"]), FakeSite.record("41_1", [])], page: "#a+b/c=")
        f.files[FakeSite.database + "meta/site"] = Data("{\"name\":\"x\",\"fields\":{\"bookNames\":{\"mapValue\":{\"fields\":{\"43\":{\"stringValue\":\"Fourth\"},\"99\":{\"stringValue\":\"x\"}}}}}}".utf8)
        let t = try await fetch(f), c = BibleChanges(from: t.published, to: t.bible)
        #expect(t.ignored == 6); #expect(c.names.map(\.after) == ["Fourth"]); #expect(c.chapters == 2)
        #expect(c.verses == [.init(book: "PSA", chapter: 2, verse: 1, title: "Book 19 2:1", before: "Book 19 chapter 2 line 1", after: "New first"), .init(book: "LUK", chapter: 1, verse: 1, title: "Book 42 1:1", before: "Book 42 chapter 1 line 1", after: "Only one"), .init(book: "LUK", chapter: 1, verse: 2, title: "Book 42 1:2", before: "Book 42 chapter 1 line 2", after: nil)])
    }
    @Test func incompleteOrOdd() async throws {
        func fails(_ e: SiteError?, _ change: (inout FakeSite) -> Void) async { var f = FakeSite(); change(&f); await #expect { try await fetch(f) } throws: { x in e == nil ? { if case .incomplete = x as? SiteError { true } else { false } }() : x as? SiteError == e } }
        let a = "garden.example/"
        await fails(.notABible("garden.example")) { $0.files[a + "data/index.js"] = nil }; await fails(.notABible("garden.example")) { $0.files[a + "data/index.js"] = Data("AB.index={\"books\":[".utf8) }; await fails(.notABible("garden.example")) { $0.files[a + "data/index.js"] = Data("AB.index=load();{}".utf8) }
        await fails(nil) { $0.files[a + "data/index.js"] = Data("AB.index={\"books\":[{\"i\":1,\"vs\":[2]}]};".utf8) }; await fails(nil) { $0.files[a + "data/json/b30.json"] = nil }; await fails(nil) { $0.files[a + "data/json/b30.json"] = Data("[[\"one\"]]".utf8) }
        await fails(nil) { $0.files[a + "data/json/b30.json"] = Data("[[\"one\",\"  \"]]".utf8) }; await fails(nil) { $0.files[a + "data/json/b30.json"] = Data("[[\"one\",\"two\"],[\"x\"]]".utf8) }; await fails(nil) { $0.files[a + "data/json/b30.json"] = Data("<html>".utf8) }
        await fails(nil) { $0.files[FakeSite.database + "chapters"] = nil }; await fails(nil) { $0.files[FakeSite.database + "chapters"] = Data("<html>".utf8) }; await fails(.tooLarge) { $0.files[a + "data/json/b30.json"] = Data(count: 6 << 20) }; await fails(.tooLarge) { $0.correct([], next: "") ; $0.correct([], next: "x"); $0.correct([], page: "#x", next: "x") }
    }
    @Test func addresses() throws {
        #expect(try BibleSite(" bible-propresenter.vercel.app ").address.absoluteString == BibleSite.home + "/"); #expect(try BibleSite("https://a.example/bible/index.html?x=1#y").address.absoluteString == "https://a.example/bible/")
        #expect(throws: SiteError.notSecure) { try BibleSite("http://a.example") }; #expect(throws: SiteError.notSecure) { try BibleSite("ftp://a.example") }
        for x in ["", "hello", "file:///etc/hosts.x", "https://me:secret@a.example"] { #expect(throws: SiteError.address, "\(x)") { try BibleSite(x) } }
        #expect(BibleSite.project("firebase: null") == nil); #expect(BibleSite.project("projectId: 'loose-one'") == nil)
        #expect(WordDifference("a b c d", "a x y d") == WordDifference("a b c d", "a x y d")); let d = WordDifference("the old gate is open", "the new gate is open"); #expect(d.before == ("the ", "old ", "gate is open") && d.after == ("the ", "new ", "gate is open")); #expect(WordDifference("one", "one two").after == ("one ", "two", ""))
    }
}
@Suite @MainActor struct BibleSiteSteps {
    private func wait(_ m: SiteModel) async throws { for _ in 0..<300 { if case .loading = m.step { try await Task.sleep(for: .milliseconds(10)) } else { return } } }
    private func changes(_ m: SiteModel) -> BibleChanges? { if case .compared(_, let c) = m.step { c } else { nil } }
    @Test func takeThenUpdate() async throws {
        let s = try Scratch(), c = s.context(), m = InterchangeModel(c), b = m.bible, site = b.site; defer { m.settings.save(); withExtendedLifetime(s) {} }
        #expect(m.options.bibleSite == BibleSite.home); m.options.bibleSite = "garden.example"; var f = FakeSite(); f.correct([FakeSite.record("1_1", ["Book 1 chapter 1 line 1", "Corrected"])]); site.get = f.get; var discarded: [String] = []; m.shelf.discard = { discarded.append($0.lastPathComponent); try? FileManager.default.removeItem(at: $0) }
        site.open(); #expect(site.isOpen); site.load(); try await wait(site); #expect(changes(site)?.verses.count == 1); #expect(m.shelf.list.items.isEmpty) // nothing is added yet
        site.confirm(); for _ in 0..<300 where site.isOpen { try await Task.sleep(for: .milliseconds(10)) }
        let i = try #require(m.shelf.list.items.first); #expect(i.site == "https://garden.example/" && i.verses == 135 && i.source == "garden.example"); #expect(b.first?.bible.book("GEN")?.chapter(1)[1].text == "Corrected")
        // The same text again: nothing to do.
        site.check(i); try await wait(site); #expect(changes(site)?.isEmpty == true); site.close()
        // A broken download leaves the text alone.
        let old = try Data(contentsOf: s("Workspace/Bibles/\(i.id.uuidString).json")); var broken = f; broken.files["garden.example/data/json/b07.json"] = nil; site.get = broken.get
        site.check(i); try await wait(site); #expect(site.problem?.contains("Nothing was changed") == true); #expect(try Data(contentsOf: s("Workspace/Bibles/\(i.id.uuidString).json")) == old); site.close()
        // Changes are shown first and replace the text only when confirmed.
        f.correct([FakeSite.record("1_1", ["Corrected again", "Corrected"])]); site.get = f.get; b.fields.type("Genesis 1:1", in: .book); #expect(b.verses.first?.text != "Corrected again")
        site.check(i); try await wait(site); #expect(changes(site)?.verses.map(\.after) == ["Corrected again"]); #expect(try Data(contentsOf: s("Workspace/Bibles/\(i.id.uuidString).json")) == old)
        site.confirm(); for _ in 0..<300 where site.isOpen { try await Task.sleep(for: .milliseconds(10)) }
        #expect(m.shelf.list.items.count == 1 && m.shelf.list.items[0].id == i.id && m.shelf.list.items[0].fingerprint != i.fingerprint); #expect(b.first?.bible.book("GEN")?.chapter(1)[0].text == "Corrected again"); #expect(try FileManager.default.contentsOfDirectory(atPath: s("Workspace/Bibles").path).count == 1); #expect(discarded.count == 1 && discarded[0].hasPrefix("Garden Text "))
    }
    @Test func stopping() async throws {
        let s = try Scratch(), m = InterchangeModel(s.context()), site = m.bible.site; defer { m.settings.save(); withExtendedLifetime(s) {} }
        site.get = { _, _ in try await Task.sleep(for: .seconds(5)); return .init(200, Data()) }; site.open(); site.load(); if case .loading = site.step {} else { Issue.record("not loading") }
        site.cancel(); if case .address = site.step {} else { Issue.record("not stopped") }; try await Task.sleep(for: .milliseconds(50)); #expect(site.problem == nil && site.isOpen); site.close(); #expect(!site.isOpen)
        m.options.bibleSite = "http://garden.example"; site.open(); site.load(); #expect(site.problem == SiteError.notSecure.errorDescription)
    }
}
@Suite struct Spelling {
    // Common words of the language in both spellings.
    @Test(arguments: [("Աստուած", "Աստված"), ("մօտ", "մոտ"), ("լոյս", "լույս"), ("Յիսուս", "Հիսուս"), ("գիւղ", "գյուղ"), ("արեւ", "արև"), ("սենեակ", "սենյակ"), ("եօթը", "յոթը"), ("ծառայ", "ծառա"), ("պատիւ", "պատիվ"), ("հովիւներ", "հովիվներ"), ("արիւն", "արյուն"), ("տուեց", "տվեց"), ("Եւա", "Եվա"), ("սէր", "սեր"), ("եւ", "և"), ("Յովհաննէս", "Հովհաննես"), ("քրիստոնեայ", "քրիստոնյա"), ("ձեւով", "ձևով")])
    func oldAndNew(_ a: String, _ b: String) {
        #expect(BibleSearch.fold(a) == BibleSearch.fold(b))
        let s = BibleSearch(Bible(name: "x", books: [.init(code: "GEN", name: "G", chapters: [[.init(1, "այստեղ \(a), ուրեմն"), .init(2, "այնտեղ \(b)։"), .init(3, "ուրիշ")]])]))
        for q in [a, b, "\"\(a)\"", b.uppercased()] { #expect(s.search(q).hits.map(\.address.verse) == [1, 2], "\(q)") }
        // While it is being typed, from the third letter on, the word stays found in its own spelling.
        for (w, v) in [(a, 1), (b, 2)] where w.count > 3 { for n in 3...w.count { let p = String(w.prefix(n)); if p.hasSuffix("ո") || p.hasSuffix("Ո") { continue }; #expect(s.search(p).hits.contains { $0.address.verse == v }, "\(p)") } }
    }
    @Test func differentWordsStayApart() { for (a, b) in [("հոգի", "հող"), ("սեր", "սար"), ("մոտ", "մատ")] { #expect(BibleSearch.fold(a) != BibleSearch.fold(b)) } }
    @Test func booksInEitherSpelling() { for (n, c) in [("Յովհաննէս 3:16", "JHN"), ("Հով 3:16", "JHN"), ("1 Հով 1:1", "1JN"), ("Յովել 1:1", "JOL"), ("Ղեւտացիս 1", "LEV")] { #expect(ReferenceParser.parse(n).passages.first?.book == c, "\(n)") } }
}
@Suite struct TypedPsalms {
    private let hebrew: Bible = { var b = FakeBible.psalms([9: 20, 10: 18, 23: 6, 51: 19, 114: 8, 115: 18, 116: 19, 147: 20], language: "hy"); b.books[0].name = "Սաղմոս"; return b }()
    private func here(_ s: String, _ b: Bible) -> String? { let r = ReferenceParser.parse(s, names: b.books.map { ($0.name, $0.code) }); return PsalmNumbers.typed(r.passages[0], name: r.names[0], in: b)?.numbers }
    @Test func russianNumbersInAnArmenianBible() {
        for (a, b) in [("Псалом 22", "23"), ("Пс 22:1", "23:1"), ("Пс. 22:4-6", "23:4–6"), ("Псалом 50:3", "51:1"), ("Пс 9", "9–10"), ("Пс 113", "114–115"), ("Псалом 146", "147:1–11"), ("Пс 90", "91")] { #expect(here(a, hebrew) == b, "\(a)") }
        for x in ["Пс 5", "Пс 150", "Psalm 23", "Սաղմոս 23", "Пс 999", "Ин 3:16"] { #expect(here(x, hebrew) == nil, "\(x)") }
    }
    @Test func otherNumbersInARussianBible() {
        var g = FakeBible.psalms([9: 39, 22: 6, 113: 26, 114: 9, 115: 10, 146: 11, 147: 9], language: "ru"); g.books[0].name = "Псалтирь"
        #expect(here("Psalm 23:1", g) == "22:1"); #expect(here("Սաղմոս 23", g) == "22"); #expect(here("Псалом 22", g) == nil); #expect(here("Псалтирь 22", g) == nil)
        // A Russian translation with the other numbering keeps its own.
        var own = hebrew; own.books[0].name = "Псалмы"; #expect(here("Псалом 23", own) == nil)
    }
    @Test @MainActor func thePageSaysSo() async throws {
        let s = try Scratch(), m = InterchangeModel(s.context()), b = m.bible; defer { m.settings.save(); withExtendedLifetime(s) {} }
        await b.take(try await m.shelf.add(hebrew, source: "x").info); b.fields.type("Пс", in: .book); #expect(b.fields.hint == nil); b.fields.type("22", in: .chapter)
        // The fields mean the numbers of this Bible, and the page says when the other tradition has another one.
        #expect(b.title(b.spot) == "Սաղմոս 22:1"); #expect(b.fields.hint?.text == "Псалом 22 of a Russian Bible is 23 here"); b.fields.useHint(); #expect(b.title(b.spot) == "Սաղմոս 23:1" && b.fields.hint == nil)
        b.fields.type("Пс 22 4", in: .book); #expect(b.fields.hint?.text == "Псалом 22:4 of a Russian Bible is 23:4 here"); b.fields.type("Սաղմոս 22", in: .book); #expect(b.fields.hint == nil); b.fields.type("Пс 5", in: .book); #expect(b.fields.hint == nil)
    }
}

/// Reads the real website. Runs only when AMVON_SITE is set; prints counts and references, never text.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_SITE"] != nil)) @MainActor struct RealSite {
    @Test(.timeLimit(.minutes(3))) func fetches() async throws {
        let s = try Scratch(), c = s.context(), shelf = BibleShelf(c.workspace), t0 = Date(), t = try await BibleSite(ProcessInfo.processInfo.environment["AMVON_SITE"]!).fetch(), b = t.bible
        print("SITE \(String(format: "%.1f", Date().timeIntervalSince(t0))) s", b.books.count, "books", b.books.reduce(0) { $0 + $1.chapters.count }, "chapters", b.verseCount, "verses", b.language, "ignored", t.ignored)
        let e = BibleChanges(from: t.published, to: b); print("SITE corrected", e.verses.count, "verses in", e.chapters, "chapters:", Set(e.verses.map { "\($0.book) \($0.chapter)" }).sorted(), "names", e.names.count)
        let i = try await shelf.add(b, source: "site", site: BibleSite.home).info; #expect(try await shelf.load(i.id).bible == b); print("SITE kept in a workspace:", shelf.list.items.map { "\($0.books) books, \($0.verses) verses" })
        for x in b.books { let r = ReferenceParser.parse("\(x.name) 1:1").passages.first?.book; if r != x.code { print("SITE name not known without the text:", x.code, r ?? "-") } }
        guard let p = ProcessInfo.processInfo.environment["AMVON_BIBLE"] else { return }
        let m = try BibleFile.read(URL(fileURLWithPath: p)); let d = BibleChanges(from: m, to: t.published); print("SITE published text against the module:", d.verses.count, "verses,", d.names.count, "names differ; module", m.name, m.abbreviation, m.books.count, m.verseCount)
        let k = try await shelf.add(m, source: "module").info; print("MODULE kept in a workspace:", k.books, "books,", k.verses, "verses")
    }
}

/// Takes the text from the website into the workspace AMVON_BIBLE_INTO, as “Get from website” does. Prints counts only.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_BIBLE_INTO"] != nil)) @MainActor struct TakeBible {
    @Test(.timeLimit(.minutes(3))) func intoAWorkspace() async throws {
        let shelf = BibleShelf(Workspace(root: URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_BIBLE_INTO"]!))), site = try BibleSite(BibleSite.home), t = try await site.fetch()
        let (i, new) = try await shelf.add(t.bible, source: site.host, site: site.address.absoluteString); shelf.list.save()
        #expect(try await shelf.load(i.id).bible == t.bible); print("TAKEN", i.books, "books,", i.verses, "verses, new:", new, "corrected:", BibleChanges(from: t.published, to: t.bible).verses.count)
    }
}
