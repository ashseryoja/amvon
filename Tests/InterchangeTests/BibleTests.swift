import Core
import Foundation
import ProFormat
import Testing
@testable import Interchange

/// Neutral text in place of a translation: only the numbers are like in a real one.
enum FakeBible {
    static func psalms(_ counts: [Int: Int], language: String = "en") -> Bible {
        Bible(name: "Psalms", language: language, books: [.init(code: "PSA", name: language == "ru" ? "Псалом" : "Psalm", chapters: (1...150).map { c in (1...(counts[c] ?? 12)).map { Bible.Verse($0, "p\(c)v\($0)") } })])
    }
    static let john = Bible(name: "Garden Text", abbreviation: "GT", language: "en", books: [
        .init(code: "GEN", name: "Genesis", chapters: [[.init(1, "The garden was quiet."), .init(2, "A river ran through it, and trees grew on both sides of the water.")]]),
        .init(code: "JHN", name: "John", chapters: [[.init(1, "one one")], [.init(1, "two one")], (1...20).map { .init($0, "Verse number \($0) speaks of the river.") }, (1...5).map { .init($0, "Fourth chapter, line \($0).") }]),
        .init(code: "JUD", name: "Jude", chapters: [(1...25).map { .init($0, "Line \($0)") }])])
}

@Suite struct BibleReferences {
    private func one(_ s: String) -> String? { let r = ReferenceParser.parse(s).passages; return r.isEmpty ? nil : r.map { "\($0.book) \($0.numbers)" }.joined(separator: " | ") }
    @Test(arguments: [("John 3:16", "JHN 3:16"), ("john 3:16-18", "JHN 3:16–18"), ("Jn 3.16", "JHN 3:16"), ("John 3 16", "JHN 3:16"), ("1 Cor 13:4-7,13", "1CO 13:4–7, 13"), ("1Cor 13:4–7; 14:1", "1CO 13:4–7; 14:1"), ("I Cor. 13", "1CO 13"), ("III John 4", "3JN 1:4"), ("1st Corinthians 2:9", "1CO 2:9"),
                      ("Psalm 23", "PSA 23"), ("Ps 1-3", "PSA 1–3"), ("Song of Songs 2:1", "SNG 2:1"), ("Jude 3", "JUD 1:3"), ("Jude 3-5", "JUD 1:3–5"), ("Jude 1:3", "JUD 1:3"), ("John 3:36-4:2", "JHN 3:36–4:2"), ("John 3:16; Rom 5:8", "JHN 3:16 | ROM 5:8"), ("John 3:16-", "JHN 3:16–"), ("Revelation 1:1", "REV 1:1"), ("Gospel of John 3:16", "JHN 3:16"), ("Philemon 6", "PHM 1:6"), ("1 John 1:9", "1JN 1:9"),
                      ("Ин. 3:16–18", "JHN 3:16–18"), ("Ин 3, 16", "JHN 3:16"), ("От Иоанна 3:16", "JHN 3:16"), ("Евангелие от Иоанна 3:16", "JHN 3:16"), ("Иоан. 3:16", "JHN 3:16"), ("1 Кор. 13:4-7,13", "1CO 13:4–7, 13"), ("1-е Коринфянам 13", "1CO 13"), ("Первое послание к Коринфянам 13:1", "1CO 13:1"), ("1 Ин 4:8", "1JN 4:8"), ("Псалом 22", "PSA 22"), ("Пс.22:1-3", "PSA 22:1–3"), ("псалтирь 118:1", "PSA 118:1"), ("Песнь Песней 2:1", "SNG 2:1"), ("Быт 1", "GEN 1"), ("1 Царств 3:10", "1SA 3:10"), ("3 Царств 3", "1KI 3"), ("Мф 5:3-12", "MAT 5:3–12"), ("Откр 21:4", "REV 21:4"), ("Иуды 3", "JUD 1:3"), ("Филиппийцам 4:13", "PHP 4:13"), ("Деян. 2:42", "ACT 2:42"), ("Иис. Нав. 1:9", "JOS 1:9"),
                      ("Հովհաննես 3:16", "JHN 3:16"), ("Սաղմոս 22", "PSA 22"), ("1 Կորնթացիներին 13:4", "1CO 13:4")])
    func areUnderstood(_ s: String, _ want: String) { #expect(one(s) == want, "\(s)") }
    @Test(arguments: ["", "hello world", "3:16", "John 3:16-14", "John 3:x", "river 5", "John 0", "Иоанна 3:99999"]) func nonsenseIsNot(_ s: String) { #expect(one(s) == nil, "\(s)") }
    @Test func namesOfTheTranslationAndBeginnings() {
        #expect(ReferenceParser.parse("Гимны 5:2", names: [("Гимны", "PSA")]).passages == [Passage(book: "PSA", ranges: [.init(.init(5, 2), .init(5, 2))])])
        #expect(ReferenceParser.parse("Ju").suggestions == ["JDG", "JUD", "JDT"]); #expect(ReferenceParser.parse("Матф").passages == [Passage(book: "MAT", ranges: [])]); #expect(ReferenceParser.parse("Colo 1:1").passages.first?.book == "COL")
    }
    @Test func everyBookIsFoundByItsNames() {
        for b in BibleBook.all { for n in b.english + b.russian + b.armenian { #expect(BibleBook.find(n).code == b.code, "\(n)") } }
        #expect(BibleBook.all.count == 84); #expect(BibleBook.number(43)?.code == "JHN"); #expect(BibleBook.number(66)?.code == "REV")
    }
    @Test func psalmNumbers() {
        let h = FakeBible.psalms([3: 8, 9: 20, 10: 18, 23: 6, 51: 19, 114: 8, 115: 18, 116: 19, 147: 20]), g = FakeBible.psalms([3: 9, 9: 39, 22: 6, 50: 21, 113: 26, 114: 9, 115: 10, 146: 11, 147: 9], language: "ru")
        #expect(g.usesGreekPsalms && !h.usesGreekPsalms)
        for (a, b) in [((1, 1), (1, 1)), ((3, 1), (3, 2)), ((9, 1), (9, 2)), ((10, 1), (9, 22)), ((10, 18), (9, 39)), ((23, 1), (22, 1)), ((51, 1), (50, 3)), ((114, 1), (113, 1)), ((115, 1), (113, 9)), ((116, 1), (114, 1)), ((116, 10), (115, 1)), ((147, 1), (146, 1)), ((147, 12), (147, 1)), ((150, 6), (150, 6))] {
            let x = VerseAddress(a.0, a.1), y = VerseAddress(b.0, b.1)
            #expect(PsalmNumbers.map(x, from: h, to: g) == y, "\(x)"); #expect(PsalmNumbers.map(y, from: g, to: h) == x, "\(y)")
        }
        #expect(PsalmNumbers.map(.init(23, 4), from: h, to: h) == VerseAddress(23, 4))
    }
}

@Suite struct BibleFiles {
    @Test func usfm() throws {
        let s = try Scratch()
        let t = """
        \\id JHN - Garden Text
        \\h John
        \\toc2 John
        \\mt1 The Book of John
        \\c 3
        \\s1 A heading
        \\p
        \\v 1 The \\w river|strong="G1"\\w* was \\add very\\add* wide\\f + \\ft A note.\\f*,
        \\q1 and \\wj deep\\wj*.
        \\v 2-3 Two\\x - \\xo 1:1 \\xt Gen 1.1\\x* together.
        \\p
        \\v 4 Fourth~verse\\zaln-s |x="1"\\* here\\zaln-e\\*.
        \\c 4
        \\v 1 Next chapter
        """
        let b = try BibleFile.read(s.write("43-JHN.usfm", t))
        #expect(b.name == "Garden Text"); #expect(b.books.map(\.code) == ["JHN"]); #expect(b.books[0].name == "John")
        #expect(b.books[0].chapter(3) == [.init(1, "The river was very wide, and deep."), .init(2, "Two together.", end: 3), .init(4, "Fourth verse here.")]); #expect(b.books[0].chapter(4) == [.init(1, "Next chapter")])
        // One file per book, in a folder and in an archive.
        try s.write("many/01GEN.sfm", "\\id GEN\n\\c 1\n\\v 1 Начало сада"); try s.write("many/43JHN.sfm", t); try s.write("many/readme.md", "x")
        let folder = try BibleFile.read(s("many")); #expect(folder.books.map(\.code) == ["GEN", "JHN"]); #expect(folder.language == "ru"); #expect(folder.books[0].name == "Бытие")
        #expect(try BibleFile.read(zipped(s, [("a/01GEN.sfm", Data("\\id GEN\n\\c 1\n\\v 1 Garden".utf8)), ("a/43JHN.sfm", Data(t.utf8))], "b.zip")).books.count == 2)
    }
    @Test func osis() throws {
        let s = try Scratch()
        let head = "<?xml version=\"1.0\"?><osis xmlns=\"http://www.bibletechnologies.net/2003/OSIS/namespace\"><osisText osisIDWork=\"GT\" xml:lang=\"en\"><header><work osisWork=\"GT\"><title>Garden Text</title><language>en</language></work></header>"
        let a = try BibleFile.read(s.write("a.xml", head + "<div type=\"book\" osisID=\"Gen\"><chapter osisID=\"Gen.1\"><title>Heading</title><verse osisID=\"Gen.1.1\">The garden <note>n</note>was <hi>quiet</hi>.</verse><verse osisID=\"Gen.1.2 Gen.1.3\">A river.</verse></chapter></div></osisText></osis>"))
        #expect(a.name == "Garden Text" && a.abbreviation == "GT" && a.language == "en"); #expect(a.books == [.init(code: "GEN", name: "Genesis", chapters: [[.init(1, "The garden was quiet."), .init(2, "A river.", end: 3)]])])
        let b = try BibleFile.read(s.write("b.osis", head + "<div type=\"book\" osisID=\"John\"><chapter sID=\"John.3\" osisID=\"John.3\"/><p><verse sID=\"John.3.1\" osisID=\"John.3.1\"/>First<lb/>line<verse eID=\"John.3.1\"/> <verse sID=\"John.3.2\" osisID=\"John.3.2\"/>second</p><p>goes on<verse eID=\"John.3.2\"/></p><chapter eID=\"John.3\"/></div></osisText></osis>"))
        #expect(b.books[0].chapter(3) == [.init(1, "First line"), .init(2, "second goes on")])
    }
    @Test func zefaniaAndOthers() throws {
        let s = try Scratch()
        let z = try BibleFile.read(s.write("z.xml", "<?xml version=\"1.0\"?><XMLBIBLE biblename=\"Other\"><INFORMATION><title>Текст сада</title><identifier>TS</identifier><language>RUS</language></INFORMATION><BIBLEBOOK bnumber=\"1\" bname=\"Бытие\" bsname=\"Быт\"><CHAPTER cnumber=\"1\"><CAPTION>Заголовок</CAPTION><VERS vnumber=\"1\">Сад <STYLE css=\"x\">был</STYLE> тих<NOTE>прим.</NOTE>.</VERS><VERS vnumber=\"2\">Река<BR/>текла.</VERS></CHAPTER></BIBLEBOOK><BIBLEBOOK bnumber=\"45\" bname=\"Иакова\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"1\">Письмо</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>"))
        #expect(z.name == "Текст сада" && z.abbreviation == "TS"); #expect(z.books.map(\.code) == ["GEN", "JAS"]); #expect(z.books[0].chapter(1) == [.init(1, "Сад был тих."), .init(2, "Река текла.")])
        let p = try BibleFile.read(s.write("p.spb", "##spDataVersion:\t1\n##Title:\tՏեքստ\n##Abbreviation:\tՏ\n1\tԾննդոց\t50\n43\tՀովհաննես\t21\n-----\nB001C001V001\t1\t1\t1\t Այգին խաղաղ էր։\nB043C003V016\t43\t3\t16\t Գետը հոսում էր։\n"))
        #expect(p.name == "Տեքստ" && p.language == "hy"); #expect(p.books.map(\.code) == ["GEN", "JHN"]); #expect(p.books[1].name == "Հովհաննես"); #expect(p.books[1].chapter(3).map(\.number) == [16])
        let x = try BibleFile.read(s.write("x.xml", "<bible translation=\"Simple\"><testament name=\"Old\"><book number=\"1\"><chapter number=\"1\"><verse number=\"1\">Garden</verse></chapter></book></testament></bible>"))
        #expect(x.name == "Simple" && x.books == [.init(code: "GEN", name: "Genesis", chapters: [[.init(1, "Garden")]])])
    }
    @Test func damagedAndHostile() throws {
        let s = try Scratch()
        #expect(throws: BibleError.unknown("a.txt")) { try BibleFile.read(s.write("a.txt", "just a letter")) }
        #expect(throws: BibleError.empty("b.xml")) { try BibleFile.read(s.write("b.xml", "<XMLBIBLE biblename=\"x\"></XMLBIBLE>")) }
        #expect(throws: XMLStream.Failure.damaged) { try BibleFile.read(s.write("c.xml", "<XMLBIBLE><BIBLEBOOK bnumber=\"1\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"1\">cut")) }
        #expect(throws: XMLStream.Failure.customEntities) { try BibleFile.read(s.write("d.xml", "<!DOCTYPE x [<!ENTITY a \"b\">]><XMLBIBLE>&a;</XMLBIBLE>")) }
        #expect(throws: BibleError.unknown("e.zip")) { try BibleFile.read(zipped(s, [("x.pdf", Data())], "e.zip")) }
        #expect(throws: (any Error).self) { try BibleFile.read(s("absent.xml")) }
        let odd = try BibleFile.read(s.write("f.usfm", "\\id GEN\n\\c 1\n\\v 1 fine \\f + never closed\n\\v 2 also\n\\c 999999\n\\v 1 no\n\\c 1\n\\v x bad\n\\v 5000 no\n\\"))
        #expect(odd.books[0].chapters.count == 1); #expect(odd.books[0].chapter(1).map(\.number) == [1, 2])
    }
}

@Suite struct Scriptures {
    private let b = FakeBible.john
    private func passage(_ s: String) -> Passage { ReferenceParser.parse(s).passages[0] }
    @Test func versesOfAPassage() {
        #expect(b.verses(passage("John 3:16-18")).map(\.verse.number) == [16, 17, 18]); #expect(b.verses(passage("John 3:19-4:2")).map(\.address) == [.init(3, 19), .init(3, 20), .init(4, 1), .init(4, 2)])
        #expect(b.verses(passage("John 4")).count == 5); #expect(b.verses(passage("John 1-4")).count == 27); #expect(b.verses(passage("John 9")).isEmpty); #expect(b.verses(passage("John 3:18-")).count == 3); #expect(b.verses(passage("Rom 1")).isEmpty)
        #expect(b.verses(passage("John 1-999")).count == 27)
    }
    @Test func versesBecomeSlides() {
        var o = ScriptureOptions(); let p = passage("John 3:1-3,5")
        let one = Scripture.slides(p, in: b, with: nil, options: o)
        #expect(one.map(\.title) == ["John 3:1", "John 3:2", "John 3:3", "John 3:5"]); #expect(one[0].texts == ["Verse number 1 speaks of the river."])
        o.versesPerSlide = 2; o.numbers = true; let two = Scripture.slides(p, in: b, with: nil, options: o)
        #expect(two.map(\.title) == ["John 3:1–2", "John 3:3", "John 3:5"]); #expect(two[0].texts == ["1 Verse number 1 speaks of the river. 2 Verse number 2 speaks of the river."])
        o.newLines = true; o.numbers = false; o.addsTranslation = true; #expect(Scripture.slides(p, in: b, with: nil, options: o)[0].texts[0].contains("\n")); #expect(Scripture.slides(p, in: b, with: nil, options: o)[0].references == ["John 3:1–2 (GT)"])
    }
    @Test func longVersesAreDivided() {
        let t = "The first sentence is here. The second one, a little longer than the first, follows it; and the third closes the verse with a few more words."
        for n in 2...4 { let d = Scripture.divide(t, n); #expect(d.count == n); #expect(d.joined(separator: " ") == t); #expect(d.map(\.count).max()! < t.count * 3 / 2 / n + 20) }
        #expect(Scripture.divide(t, 2)[0].last == ";" || Scripture.divide(t, 2)[0].last == "." || Scripture.divide(t, 2)[0].last == ","); #expect(Scripture.divide("word", 3) == ["word"])
        var o = ScriptureOptions(); o.longest = 40; let s = Scripture.slides(passage("Gen 1:1-2"), in: b, with: nil, options: o); #expect(s.count == 3); #expect(s.map(\.title) == ["Genesis 1:1", "Genesis 1:2", "Genesis 1:2"])
    }
    @Test func twoTranslationsSideBySide() throws {
        let ru = Bible(name: "Текст", language: "ru", books: [.init(code: "JHN", name: "Иоанна", chapters: [[], [], [.init(1, "Первый"), .init(2, "Второй и третий", end: 3)]])])
        var o = ScriptureOptions(); o.firstBox = "Original"; o.secondBox = "Русский"; o.sideBySide = true
        let s = Scripture.slides(passage("John 3:1-4"), in: b, with: ru, options: o)
        #expect(s.map { $0.texts[1] } == ["Первый", "Второй и третий", "Второй и третий", ""]); #expect(s[1].references == ["John 3:2", "Иоанна 3:2–3"])
        o.versesPerSlide = 3; #expect(Scripture.slides(passage("John 3:1-3"), in: b, with: ru, options: o)[0].texts[1] == "Первый Второй и третий")
        let p = try ProPresentation(data: Scripture.presentation("John 3", [("John 3:1–4", s)], options: o, builder: DeckBuilder()).encoded())
        #expect(p.groups.map(\.name) == ["John 3:1–4"]); #expect(p.cues.count == 4); let e = p.cues[0].slide!.elements
        #expect(e.map(\.name) == ["Original", "Русский"]); #expect(e.map(Plain.text) == ["Verse number 1 speaks of the river.\nJohn 3:1", "Первый\nИоанна 3:1"]); #expect(e[0].frame.x + e[0].frame.width < e[1].frame.x)
        // The psalm numbers of the second translation differ.
        let h = FakeBible.psalms([9: 20, 10: 18, 23: 6]), g = FakeBible.psalms([9: 39, 22: 6], language: "ru")
        #expect(Scripture.slides(passage("Psalm 23:1"), in: h, with: g, options: ScriptureOptions())[0].texts == ["p23v1", "p22v1"]); #expect(Scripture.slides(passage("Псалом 22:1"), in: g, with: h, options: ScriptureOptions())[0].references == ["Псалом 22:1", "Psalm 23:1"])
    }
    @Test func referencePlaces() {
        let s = Scripture.slides(passage("John 3:16"), in: b, with: nil, options: ScriptureOptions())[0]
        func made(_ r: ScriptureOptions.Reference) -> [String] { var o = ScriptureOptions(); o.reference = r; return Scripture.cue(s, o, DeckBuilder()).slide!.elements.map(Plain.text) }
        let t = "Verse number 16 speaks of the river."
        #expect(made(.after) == ["\(t)\nJohn 3:16"]); #expect(made(.before) == ["John 3:16\n\(t)"]); #expect(made(.none) == [t]); #expect(made(.box) == [t, "John 3:16"])
    }
    @Test func search() {
        let s = BibleSearch(Bible(name: "x", books: [.init(code: "GEN", name: "G", chapters: [[.init(1, "Ёлка и река, тихая вода."), .init(2, "Реки текут к морю"), .init(3, "Дальняя прорека"), .init(4, "Garden’s café — quiet water"), .init(5, "Այգին և գետը։ Խաղա՛ղ օր")]])]))
        func find(_ q: String) -> [Int] { s.search(q).hits.map(\.address.verse) }
        #expect(find("рек") == [1, 2]); #expect(find("ЕЛКА вода") == [1]); #expect(find("\"тихая вода\"") == [1]); #expect(find("\"вода тихая\"").isEmpty); #expect(find("cafe") == [4]); #expect(find("gardens") == [4]); #expect(find("եւ գետը") == [5]); #expect(find("խաղաղ") == [5]); #expect(find("").isEmpty); #expect(find("море река").isEmpty)
        #expect(BibleSearch(FakeBible.john).search("river", limit: 5).hits.count == 5); #expect(BibleSearch(FakeBible.john).search("river", limit: 5).total == 21)
    }
}

@Suite @MainActor struct Shelf {
    @Test func translationsAreKept() async throws {
        let s = try Scratch(), c = s.context(), shelf = BibleShelf(c.workspace), u = try s.write("jhn.usfm", "\\id JHN - Garden Text\n\\h John\n\\c 3\n\\v 16 The river ran.")
        let (i, new) = try await shelf.add(u); #expect(new && i.name == "Garden Text" && i.verses == 1); #expect(try await shelf.add(u).isNew == false); #expect(shelf.list.items.count == 1)
        let again = BibleShelf(c.workspace); #expect(try await again.load(i.id).bible.books[0].chapter(3)[0].text == "The river ran.")
        await #expect(throws: BibleError.self) { try await shelf.add(s.write("bad.txt", "nothing")) }
    }
    @Test func passagesGoOnAirAndOldOnesGo() throws {
        let s = try Scratch(), c = s.context(), slides = Scripture.slides(ReferenceParser.parse("John 3:1-3").passages[0], in: FakeBible.john, with: nil, options: ScriptureOptions())
        let p = Scripture.presentation("John 3:1–3", [("John 3:1–3", slides)], options: ScriptureOptions(), builder: DeckBuilder())
        let d = try PassageFiles.open(p, context: c); #expect(c.commands.show(cue: d.content.cues[0].id, in: d)); #expect(c.live.slide?.total == 3)
        #expect(c.commands.run(.nextSlide)); #expect(c.live.slide?.index == 1); #expect(d.url.lastPathComponent == "John 3-1–3.pro")
        for _ in 0..<(PassageFiles.keep + 5) { _ = try PassageFiles.open(p, context: c) }
        let n = try FileManager.default.contentsOfDirectory(atPath: d.url.deletingLastPathComponent().path).count
        #expect(n <= PassageFiles.keep + 1); #expect(FileManager.default.fileExists(atPath: d.url.path)) // still on air
        #expect(c.workspace.libraries.map(\.name) == ["Default"])
    }
}
