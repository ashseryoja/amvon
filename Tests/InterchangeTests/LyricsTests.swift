import Core
import ProFormat
import Testing
@testable import Interchange

@Suite struct Lyrics {
    private func parse(_ t: String, second: String = "", _ change: (inout LyricOptions) -> Void = { _ in }) -> LyricDeck { var o = LyricOptions(); change(&o); return LyricParser.parse(t, second: second, options: o) }

    @Test func blankLinesDivideSlides() {
        let d = parse("one\ntwo\n\nthree\n\n\n\nfour\n")
        #expect(d.sections.map(\.name) == ["Verse 1"]); #expect(d.sections[0].slides == [["one\ntwo"], ["three"], ["four"]]); #expect(d.order == nil); #expect(d.title == nil)
        #expect(parse(" \n\n ").sections.isEmpty)
        #expect(parse("a\r\nb\r\n\r\nc").sections[0].slides == [["a\nb"], ["c"]])
    }
    @Test(arguments: [("Verse 2", SectionKind.verse, 2), ("[Chorus]", .chorus, nil), ("VERSE 1:", .verse, 1), ("Bridge x2", .bridge, nil), ("(Pre-Chorus)", .preChorus, nil), ("2nd verse", .verse, 2), ("C2", .chorus, 2), ("Outro", .ending, nil),
                       ("Куплет 1", .verse, 1), ("1 куплет", .verse, 1), ("2-й куплет:", .verse, 2), ("Припев:", .chorus, nil), ("ПРИПЕВ 2 раза", .chorus, nil), ("Предприпев", .preChorus, nil), ("Бридж", .bridge, nil), ("[П]", .chorus, nil), ("Проигрыш", .interlude, nil), ("Вступление", .intro, nil), ("Концовка", .ending, nil),
                       ("Տուն 1", .verse, 1), ("Կրկներգ", .chorus, nil), ("1-ին տուն", .verse, 1), ("Նախակրկներգ", .preChorus, nil), ("Կամուրջ:", .bridge, nil)] as [(String, SectionKind, Int?)])
    func groupNamesAreRecognised(_ line: String, _ kind: SectionKind, _ number: Int?) {
        let h = LyricParser.header(line)
        #expect(h?.kind == kind, "\(line)"); #expect(h?.number == number, "\(line)"); #expect(h?.rest == "", "\(line)")
    }
    @Test(arguments: ["Мост над рекой широкой", "Verses are read aloud", "Припевая весело", "I walk alone", "к тебе", "The bridge is long", "a", "п"]) func ordinaryLinesAreNotGroups(_ line: String) { #expect(LyricParser.header(line, startsBlock: false) == nil, "\(line)") }
    @Test func groupsTitleAndRepeats() {
        let d = parse("Morning walk\n\nVerse 1\nfirst\n\nsecond\n\nChorus\nsing along\n\nVerse 2\nthird\n\nChorus")
        #expect(d.title == "Morning walk"); #expect(d.sections.map(\.name) == ["Verse 1", "Chorus", "Verse 2"]); #expect(d.sections[0].slides == [["first"], ["second"]]); #expect(d.order == [0, 1, 2, 1])
        let written = parse("Припев:\nпоём\n\nКуплет\nидём\n\nПрипев:\nпоём\n\nКуплет\nбежим")
        #expect(written.sections.map(\.name) == ["Chorus", "Verse 1", "Verse 2"]); #expect(written.order == [0, 1, 0, 2])
        let inline = parse("1. First line\nmore\n\n2. Second line\n\nChorus: together")
        #expect(inline.sections.map(\.name) == ["Verse 1", "Verse 2", "Chorus"]); #expect(inline.sections[0].slides == [["First line\nmore"]]); #expect(inline.sections[2].slides == [["together"]])
        let different = parse("Chorus\none\n\nChorus\ntwo")
        #expect(different.sections.map(\.name) == ["Chorus", "Chorus 2"]); #expect(different.order == nil)
        #expect(parse("Verse 1\nfirst") { $0.recognisesGroups = false }.sections[0].slides == [["Verse 1\nfirst"]])
    }
    @Test func linesPerSlide() {
        let d = parse("1a\n2a\n3a\n4a\n5a") { $0.linesPerSlide = 2 }
        #expect(d.sections[0].slides == [["1a\n2a"], ["3a\n4a"], ["5a"]])
        let two = parse("один\nдва\nтри\nчетыре\nմեկ\nերկու") { $0.twoLanguages = true; $0.linesPerSlide = 2 }
        #expect(two.sections[0].slides == [["один\nдва", "մեկ"], ["три\nчетыре", "երկու"]])
    }
    @Test func twoLanguagesInEveryPairing() {
        let want = [["раз\nдва", "մեկ\nերկու"], ["три", "երեք"]]
        #expect(parse("раз\nдва\nմեկ\nերկու\n\nтри\n\nերեք") { $0.twoLanguages = true }.sections[0].slides == want)
        #expect(parse("раз\nմեկ\nдва\nերկու\n\nтри\nերեք") { $0.twoLanguages = true; $0.pairing = .lines }.sections[0].slides == want)
        #expect(parse("раз\nдва\n\nմեկ\nերկու\n\nтри\n\nերեք") { $0.twoLanguages = true; $0.pairing = .blocks }.sections[0].slides == want)
        let d = parse("раз\nдва\n\nтри", second: "մեկ\nերկու\n\nերեք") { $0.twoLanguages = true; $0.pairing = .separate }
        #expect(d.sections[0].slides == want); #expect(d.boxes == ["Original", "Armenian"])
        // Groups of the second text are matched by name, not by place.
        let g = parse("Куплет 1\nраз\n\nПрипев\nдва", second: "Կրկներգ\nերկու\n\nՏուն 1\nմեկ") { $0.twoLanguages = true; $0.pairing = .separate }
        #expect(g.sections.map(\.slides) == [[["раз", "մեկ"]], [["два", "երկու"]]])
        // A Latin word does not move a Russian line to the other box.
        #expect(parse("раз\nմեկ\n\nдва\nերկու 2x") { $0.twoLanguages = true }.sections[0].slides == [["раз", "մեկ"], ["два", "երկու 2x"]])
    }
    @Test func deckBecomesAPresentation() throws {
        let groups = [NamedColor("Verse", ProColor(1, 0, 0)), NamedColor("Chorus", ProColor(0, 1, 0), key: "C")]
        let d = parse("Verse 1\nраз\nմեկ\n\nChorus\nдва\nերկու\n\nVerse 1") { $0.twoLanguages = true }
        let p: ProPresentation = try ProPresentation(data: DeckBuilder(groups: groups).presentation("Song", deck: d).encoded())
        #expect(p.name == "Song"); #expect(p.groups.map(\.name) == ["Verse 1", "Chorus"]); #expect(p.groups[0].color == ProColor(1, 0, 0)); #expect(p.groups[1].hotKey == 3)
        #expect(p.arrangements.count == 1); #expect(texts(p) == [["раз", "մեկ"], ["два", "երկու"], ["раз", "մեկ"]])
        #expect(p.cues[0].slide?.elements.map(\.name) == ["Original", "Armenian"])
        #expect(Set(p.cues.flatMap { $0.slide!.elements.map(\.id) }).count == 4)
    }
    @Test func fileNamesAreSafe() {
        #expect(FileName.safe("a/b:c") == "a-b-c"); #expect(FileName.safe("..") == "Untitled"); #expect(FileName.safe("../x") == "-x"); #expect(FileName.safe("  ") == "Untitled"); #expect(FileName.safe(String(repeating: "я", count: 400)).utf8.count <= 180)
    }
}
