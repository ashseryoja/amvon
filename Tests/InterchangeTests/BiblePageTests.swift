import AppKit
import Core
import ProFormat
import Render
import SwiftUI
import Testing
@testable import Interchange

/// The page in a real, invisible window, driven by key presses as they come from a keyboard.
@Suite(.serialized) @MainActor struct BiblePages {
    /// Forty verses to a chapter, fifty chapters to a book: neutral text, only the numbers are like in a real Bible.
    nonisolated static let text: Bible = {
        func book(_ c: String, _ n: String, _ chapters: Int, _ verses: Int = 40) -> Bible.Book { .init(code: c, name: n, chapters: (1...chapters).map { k in (1...verses).map { .init($0, "\(n) line \(k) \($0) by the river") } }) }
        return Bible(name: "Garden Text", abbreviation: "GT", language: "hy", books: [book("GEN", "Ծննդոց", 50), book("JOB", "Հոբ", 42), book("ISA", "Եսայի", 66), book("JOL", "Հովել", 3), book("MRK", "Մարկոս", 16), book("JHN", "Հովհաննես", 21), book("1CO", "1 Կորնթացիներին", 16), book("2CO", "2 Կորնթացիներին", 13), book("1JN", "1 Հովհաննես", 5), book("JUD", "Հուդա", 1, 25)])
    }()
    @MainActor final class Desk {
        let s: Scratch, c: AppContext, m: InterchangeModel, w: NSWindow
        var b: BibleModel { m.bible }
        init(_ text: Bible = BiblePages.text, windowed: Bool = true) async throws {
            s = try Scratch(); c = s.context(); m = InterchangeModel(c); c.ui.mode = "bible"
            _ = NSApplication.shared
            w = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: 1200, height: 760), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false
            _ = try await m.shelf.add(text, source: "x"); await b.start()
            guard windowed else { return }
            w.contentView = NSHostingView(rootView: BiblePage(m).frame(width: 1200, height: 760)); w.layoutIfNeeded()
            for _ in 0..<100 where b.fields.entry != .book { try await Task.sleep(for: .milliseconds(10)) }
        }
        func close() { w.contentView = nil; m.settings.save(); withExtendedLifetime(s) {} }
        func press(_ code: UInt16, _ text: String, _ flags: NSEvent.ModifierFlags = []) {
            w.sendEvent(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: flags, timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: w.windowNumber, context: nil, characters: text, charactersIgnoringModifiers: text, isARepeat: false, keyCode: code)!)
        }
        /// Letters and digits as they are, and ⇥ ⇤ ↩ ↓ ↑ → ← ⤓ ⎋ for the keys. No pauses: faster than anybody types.
        func keys(_ s: String) {
            for x in s {
                switch x {
                case "⇥": press(48, "\t"); case "⇤": press(48, "\u{19}", .shift); case "↩": press(36, "\r"); case "⎋": press(53, "\u{1B}")
                case "↓": press(125, "\u{F701}", [.numericPad, .function]); case "↑": press(126, "\u{F700}", [.numericPad, .function]); case "→": press(124, "\u{F703}", [.numericPad, .function]); case "←": press(123, "\u{F702}", [.numericPad, .function])
                case "⇓": press(125, "\u{F701}", [.numericPad, .function, .shift]); case "⇑": press(126, "\u{F700}", [.numericPad, .function, .shift]); case "⤓": press(121, "\u{F72D}", .function); case "⤒": press(116, "\u{F72C}", .function)
                default: press(0, String(x))
                }
            }
        }
        var chosen: String { b.title(b.spot) }
        var onScreen: String? { c.live.slide?.slide.elements.first.map(Plain.text) }
        /// What the field with the keys shows.
        var field: String? { (w.firstResponder as? NSText)?.string }
        func settle() async { try? await Task.sleep(for: .milliseconds(80)); w.layoutIfNeeded() }
    }

    @Test func bookChapterVerseReturn() async throws {
        let d = try await Desk(); defer { d.close() }
        #expect(d.b.fields.entry == .book)
        // Russian names for an Armenian text, all in one breath.
        d.keys("ин"); #expect(d.b.fields.texts == [.book: "ин", .chapter: "1", .verse: "1"]); d.keys(" 3 16"); #expect(d.b.fields.texts[.chapter] == "3" && d.b.fields.texts[.verse] == "16"); d.keys("⎋ин⇥3"); #expect(d.b.fields.texts == [.book: "Հովհաննես", .chapter: "3", .verse: "1"])
        d.keys("⇥16"); #expect(d.b.fields.entry == .verse); #expect(d.chosen == "Հովհաննես 3:16"); #expect(d.c.live.slide == nil)
        d.keys("↩"); #expect(d.onScreen == "Հովհաննես line 3 16 by the river\nՀովհաննես 3:16"); #expect(d.b.air?.spot == d.b.spot); #expect(d.field == "16")
        // Another verse of the chapter is a number and Return. The next book is typed straight away.
        d.keys("2↩"); #expect(d.onScreen?.hasPrefix("Հովհաննես line 3 2 by") == true)
        d.keys("мар⇥4⇥1↩"); #expect(d.onScreen?.hasPrefix("Մարկոս line 4 1 by") == true); await d.settle(); #expect(d.b.fields.texts[.book] == "Մարկոս" && d.b.fields.texts[.chapter] == "4" && d.b.fields.texts[.verse] == "1"); #expect(d.b.fields.matches == nil)
        #expect(d.m.options.recentPassages == ["Մարկոս 4:1", "Հովհաննես 3:2", "Հովհաննես 3:16"])
        // Tab goes round, Shift-Tab back.
        d.keys("⇥"); #expect(d.b.fields.entry == .book && d.field == "Մարկոս"); d.keys("⇤"); #expect(d.b.fields.entry == .verse); d.keys("⇤"); #expect(d.b.fields.entry == .chapter && d.field == "4")
        // Return leads on as well as Tab does, and only a verse goes to the screen.
        d.keys("⎋john↩5↩"); #expect(d.b.fields.entry == .verse); #expect(d.onScreen?.hasPrefix("Մարկոս line 4 1 by") == true); d.keys("7↩"); #expect(d.onScreen?.hasPrefix("Հովհաննես line 5 7 by") == true)
    }
    @Test func inOneLine() async throws {
        let d = try await Desk(); defer { d.close() }
        for (t, want) in [("ин 3 16↩", "Հովհաննես 3:16"), ("1 кор 13:4-7↩", "1 Կորնթացիներին 13:4–7"), ("1кор 2 9↩", "1 Կորնթացիներին 2:9"), ("Հուդա 5↩", "Հուդա 1:5"), ("isa 53 5↩", "Եսայի 53:5")] { d.keys("⎋\(t)"); #expect(d.b.air.map { d.b.title($0.spot) } == want, "\(t)") }
        d.keys("⎋ин 4↩"); #expect(d.b.fields.entry == .verse && d.chosen == "Հովհաննես 4:1"); #expect(d.b.air.map { d.b.title($0.spot) } == "Եսայի 53:5")
        // “3:16” typed into the chapter.
        d.keys("⎋ин⇥3:16↩"); #expect(d.b.air.map { d.b.title($0.spot) } == "Հովհաննես 3:16")
    }
    @Test func booksWhileTyping() async throws {
        let d = try await Desk(); defer { d.close() }
        d.keys("и"); #expect(d.b.fields.matches?.map(\.code) == ["JOB", "ISA", "JOL", "JHN", "1JN", "JUD"]); #expect(d.b.spot.book == "JOB"); #expect(d.b.fields.matches?.first?.said == "Иов")
        d.keys("↓↓"); #expect(d.b.spot.book == "JOL"); #expect(d.b.fields.matches?.count == 6 && d.field == "и"); d.keys("⇥2⇥3↩"); #expect(d.onScreen?.hasPrefix("Հովել line 2 3 by") == true)
        for (t, c) in [("ин", "JHN"), ("кор", "1CO"), ("2 к", "2CO"), ("2к", "2CO"), ("1 ин", "1JN"), ("հովհ", "JHN"), ("հովե", "JOL"), ("rev", nil), ("коринф", "1CO"), ("by", "JHN"), ("bjfy", "JHN"), ("ощрт", "JHN"), ("Иоанна", "JHN"), ("Первое послание к Коринфянам", "1CO")] as [(String, String?)] {
            #expect(d.b.first?.finder.find(t).first?.code == c, "\(t)")
        }
        #expect(d.b.first?.finder.find("ин").map(\.code) == ["JHN", "1JN"]); #expect(d.b.first?.finder.find("ин").first?.said == "Иоанна"); #expect(d.b.first?.finder.find("հովհ").first?.said == nil)
    }
    @Test func numbersThatAreNotThere() async throws {
        let d = try await Desk(); defer { d.close() }
        d.keys("ин⇥3⇥16↩"); let on = d.onScreen
        d.keys("41"); #expect(d.b.fields.trouble?.text == "Հովհաննես 3 has 40 verses"); d.keys("↩"); #expect(d.onScreen == on)
        d.keys("⇤99"); #expect(d.b.fields.trouble?.text == "Հովհաննես has 21 chapters"); d.keys("⇥"); #expect(d.b.fields.entry == .chapter); d.keys("↩"); #expect(d.b.fields.entry == .chapter); #expect(d.chosen.hasPrefix("Հովհաննես 9:"))
        d.keys("2⇥↩"); #expect(d.onScreen?.hasPrefix("Հովհաննես line 2 1 by") == true)
        // No such book: Return looks for the words in the text instead.
        d.keys("⎋river⇥"); #expect(d.b.fields.entry == .book && d.b.fields.matches == [] && d.b.fields.trouble != nil); d.keys("↩"); #expect(d.b.fields.entry == .words && d.b.fields.texts[.words] == "river")
        for _ in 0..<200 where d.b.words.hits.isEmpty { try await Task.sleep(for: .milliseconds(10)) }
        #expect(d.b.words.total == d.b.first!.bible.verseCount && d.b.words.hits.count == 300); d.keys("↓↓↩"); #expect(d.onScreen?.hasPrefix("Ծննդոց line 1 3 by") == true); #expect(d.b.fields.entry == .words)
        d.b.searchesBook = true; for _ in 0..<200 where d.b.words.total != 2000 { try await Task.sleep(for: .milliseconds(10)) }; #expect(d.b.words.total == 2000)
        d.keys("⎋"); #expect(!d.b.fields.isSearching && d.b.fields.entry == .book && d.chosen == "Ծննդոց 1:3"); #expect(d.b.words.hits.isEmpty)
    }
    @Test func theScreenGoesAlong() async throws {
        let d = try await Desk(); defer { d.close() }; let folder = d.c.workspace.root.appendingPathComponent("Passages")
        func files() -> Int { ((try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []).count }
        // Before Return the arrows only choose. Afterwards they turn the pages on the screen.
        d.keys("ин⇥3⇥38↓"); #expect(d.chosen == "Հովհաննես 3:39" && d.c.live.slide == nil); d.keys("↑↩↓"); #expect(d.onScreen?.contains("line 3 39 ") == true && d.chosen == "Հովհաննես 3:39" && d.field == "39")
        d.keys("→"); #expect(d.onScreen?.contains("line 3 40 ") == true); #expect(files() == 1)
        // Over the end of the chapter and back.
        d.keys(" "); #expect(d.onScreen?.contains("line 4 1 ") == true && d.chosen == "Հովհաննես 4:1"); d.keys("←"); #expect(d.onScreen?.contains("line 3 40 ") == true); #expect(files() == 2); d.keys("↓⤓⤓"); #expect(d.onScreen?.contains("line 4 3 ") == true); d.keys("⤒"); #expect(d.onScreen?.contains("line 4 2 ") == true)
        // A number that is being typed leaves the screen alone, and Page Down still belongs to it.
        d.keys("9"); #expect(d.chosen == "Հովհաննես 4:9" && d.onScreen?.contains("line 4 2 ") == true); d.keys("↓"); #expect(d.chosen == "Հովհաննես 4:10" && d.onScreen?.contains("line 4 2 ") == true); d.keys("⤓"); #expect(d.onScreen?.contains("line 4 3 ") == true && d.chosen == "Հովհաննես 4:10")
        d.keys("↩"); #expect(d.onScreen?.contains("line 4 10 ") == true)
        // A remote goes on from here, and the page follows.
        #expect(d.c.commands.run(.nextSlide)); await d.settle(); #expect(d.chosen == "Հովհաննես 4:11" && d.field == "11" && d.b.air?.spot == d.b.spot)
        // Cleared: the arrows choose again.
        d.b.clear(); await d.settle(); #expect(d.b.air == nil && d.c.live.slide == nil); d.keys("↓"); #expect(d.chosen == "Հովհաննես 4:12" && d.c.live.slide == nil)
        // The last verse of a book is the end.
        d.keys("⎋ин 21 40↩↓"); #expect(d.onScreen?.contains("line 21 40 ") == true)
    }
    @Test func severalVerses() async throws {
        let d = try await Desk(); defer { d.close() }
        d.keys("ин⇥3⇥16-18↩"); #expect(d.chosen == "Հովհաննես 3:16–18" && d.field == "16–18"); let t = try #require(d.onScreen); #expect(t.contains("line 3 16 ") && t.contains("line 3 18 ") && t.hasSuffix("3:16–18"))
        d.keys("↓"); #expect(d.onScreen?.contains("line 3 19 ") == true && d.chosen == "Հովհաննես 3:19"); d.keys("↑"); #expect(d.onScreen?.hasSuffix("3:16–18") == true && d.chosen == "Հովհաննես 3:16–18")
        // Shift and the arrows take more or fewer. One verse alone is not part of the three any more.
        d.keys("5⇓⇓⇑"); #expect(d.chosen == "Հովհաննես 3:5–6"); d.keys("↩"); #expect(d.onScreen?.hasSuffix("3:5–6") == true); d.keys("17↩"); #expect(d.onScreen?.hasSuffix("3:17") == true && d.onScreen?.contains("line 3 16") == false)
        d.b.options.versesPerSlide = 2; d.keys("3↩"); #expect(d.onScreen?.hasSuffix("3:3–4") == true); d.keys("↓"); #expect(d.onScreen?.hasSuffix("3:5–6") == true)
        // The options are changed while a verse is on: the next one has them.
        d.b.options.versesPerSlide = 1; d.b.options.reference = .none; d.keys("↓"); #expect(d.onScreen?.hasPrefix("Հովհաննես line 3 7 by the river") == true && d.onScreen?.contains("\n") == false)
        d.b.choose(verse: 9); d.b.choose(verse: 12, upTo: true); #expect(d.chosen == "Հովհաննես 3:9–12"); d.b.choose(verse: 7, upTo: true); #expect(d.chosen == "Հովհաննես 3:7–12")
    }
    @Test func longAndJoinedVerses() async throws {
        let long = (1...40).map { "Sentence \($0) is here." }.joined(separator: " ")
        let d = try await Desk(Bible(name: "T", language: "en", books: [.init(code: "JHN", name: "John", chapters: [[.init(1, "one"), .init(2, long), .init(3, "three to five", end: 5), .init(6, "six")], [], [.init(1, "third chapter")]])])); defer { d.close() }
        d.keys("john⇥1⇥2↩"); let n = try #require(d.b.air?.parts); #expect(n > 2 && d.b.air?.part == 1); d.keys("↓"); #expect(d.b.air?.part == 2 && d.chosen == "John 1:2"); d.keys(String(repeating: "↓", count: n - 1)); #expect(d.chosen == "John 1:3–5" && d.field == "3–5")
        d.keys("↑"); #expect(d.b.air?.part == n && d.chosen == "John 1:2"); d.keys("4↩"); #expect(d.b.air.map { d.b.title($0.spot) } == "John 1:3–5"); d.keys("↓"); #expect(d.chosen == "John 1:6")
        // A chapter this Bible does not have is stepped over.
        d.keys("↓"); #expect(d.chosen == "John 3:1" && d.onScreen?.hasPrefix("third chapter") == true); d.keys("↑"); #expect(d.chosen == "John 1:6"); d.keys("⇤2"); #expect(d.b.fields.trouble?.text == "John 2 is not in this Bible"); d.keys("⎋⇥↓"); #expect(d.chosen == "John 3:1")
    }
    @Test func typedBeforeTheTextIsThere() async throws {
        let s = try Scratch(), c = s.context(), shelf = BibleShelf(c.workspace); _ = try await shelf.add(Self.text, source: "x"); shelf.list.save()
        let m = InterchangeModel(c), b = m.bible; defer { m.settings.save(); withExtendedLifetime(s) {} }
        b.fields.type("ин 3 1", in: .book); b.fields.type("ин 3 16", in: .book); #expect(b.first == nil && b.fields.texts[.book] == "ин 3 16"); await b.start(); #expect(b.title(b.spot) == "Հովհաննես 3:16" && b.fields.texts[.book] == "ин 3 16")
    }
    /// A style made for songs: big letters with nothing that makes them smaller, and the place for the other language under the picture.
    static func style(_ boxes: [(String, ProRect)]) -> ProSlide {
        var s = ProSlide(size: .init(1920, 1080))
        s.elements = boxes.map { n, f in var e = DeckBuilder().element(.init(n, "Words", frame: f, fontSize: 130)); e.textScaling = .none; return e }
        return s
    }
    static let oneSeen = [("Original", ProRect(30, 1190, 1850, 64)), ("Armenian", ProRect(90, 0, 1735, 450))]
    /// From the keys to the light on the screen, in the style of that screen.
    @Test func peopleSeeTheWholeVerse() async throws {
        let long = String(repeating: "Over the river and under the trees we go ", count: 6), d = try await Desk(Bible(name: "Long", language: "hy", books: [.init(code: "JHN", name: "Հովհաննես", chapters: [[.init(1, long), .init(2, "Short")]])]), windowed: false); defer { d.close() }
        var theme = ProTheme(), one = ProTheme.Slide(raw: WireMessage()); one.name = "Songs"; one.slide = Self.style(Self.oneSeen); theme.slides = [one]
        let folder = d.c.workspace.themesURL.appendingPathComponent("Songs"); try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true); try theme.encoded().write(to: folder.appendingPathComponent("Theme"))
        let screen = try #require(d.c.workspace.screens.items.first { !$0.isStage }).id; var look = LookSpec(name: "Songs"), s = LookSpec.Screen(); s.theme = ThemeReference(theme: "Songs", slideID: try #require(d.c.workspace.theme("Songs")).slides[0].id); look.screens[screen] = s
        d.c.workspace.looks.items = [look]; d.c.live.lookID = look.id; d.c.live.slideTransition = Core.Transition(.cut)
        let size = CGSize(width: 480, height: 270), out = OutputCompositor(context: d.c, screenID: screen); out.resize(to: size, scale: 1); let frames = try #require(FrameRenderer(out.root, size: size))
        /// Rows of the picture with light in them.
        func rows() throws -> [Int] {
            out.refresh(animated: false); let r = NSBitmapImageRep(cgImage: try #require(frames.image(at: CACurrentMediaTime())))
            return (0..<r.pixelsHigh).filter { y in stride(from: 0, to: r.pixelsWide, by: 2).contains { (r.colorAt(x: $0, y: y)?.brightnessComponent ?? 0) > 0.4 } }
        }
        #expect(try rows().isEmpty); d.b.fields.type("ин 1 1", in: .book); d.b.show(); #expect(d.c.live.slide?.fits == true)
        let lit = try rows(); #expect(lit.count > 40, "it is there"); #expect(lit.first! > 0 && lit.last! <= 112, "inside its place: \(lit.first!)–\(lit.last!)")
        let on = try #require(d.c.live.slide?.slide), words = TextLayout(Theming.fit(one.slide, to: on).elements[0]); #expect(words.height <= words.area.height && words.height > words.area.height * 0.8, "all of it, and as big as the place allows")
        // The same words as a song are left the way the style has them.
        d.c.live.slide?.fits = false; #expect(try rows().isEmpty); d.b.clear(); #expect(try rows().isEmpty)
    }
    @Test func placesInAStyle() throws {
        func dressed(_ texts: [(String, String)], _ boxes: [(String, ProRect)], across: Bool = false) -> [ProElement] {
            let b = DeckBuilder(); var x = b.boxes(texts.map { ($0.0, $0.1) }); if across { x[0].frame = ProRect(90, 90, 800, 900); x[1].frame = ProRect(1000, 90, 800, 900) }
            return Theming.fit(Self.style(boxes), to: b.cue(x).slide!).elements
        }
        let verse = String(repeating: "word ", count: 40), one = dressed([("Original", verse)], Self.oneSeen); #expect(one.map(\.frame) == [Self.oneSeen[1].1] && one[0].textScaling == .fontDown)
        // Two texts and one place: they share it, and the longer one gets more of it.
        let two = dressed([("Original", verse), ("Armenian", verse + verse)], Self.oneSeen); #expect(two.count == 2 && two[0].frame.y == 0 && two[0].frame.height < two[1].frame.height); #expect(two[0].frame.y + two[0].frame.height < two[1].frame.y && two[1].frame.y + two[1].frame.height <= 450.5)
        let beside = dressed([("Original", verse), ("Armenian", verse)], Self.oneSeen, across: true); #expect(beside[0].frame.x + beside[0].frame.width < beside[1].frame.x && beside[1].frame.height == 450)
        // Two places: each text has its own, whatever the order.
        let own = dressed([("Armenian", "a"), ("Original", "b")], [("Original", ProRect(0, 0, 1920, 500)), ("Armenian", ProRect(0, 540, 1920, 500))]); #expect(own.map(\.frame.y) == [540, 0])
        // Nothing to be seen in the style at all: it is as with songs.
        #expect(dressed([("Original", verse)], [Self.oneSeen[0]])[0].frame == Self.oneSeen[0].1)
    }
    @Test func theFileSaysItIsScripture() async throws {
        let d = try await Desk(windowed: false); defer { d.close() }
        d.b.fields.type("ин 3 16-18", in: .book); d.b.save(); let p = try ProPresentation(data: Data(contentsOf: try #require(d.b.saved))); #expect(p.isScripture)
        let m = try #require(p.raw.message(15)); #expect(m.string(2) == "Հովհաննես" && m.message(3)?.int(1) == 3 && m.message(3)?.int(2) == 3 && m.message(4)?.int(1) == 16 && m.message(4)?.int(2) == 18 && m.string(5) == "Garden Text" && m.string(6) == "GT")
        #expect(!ProPresentation(name: "Song").isScripture)
        if FileManager.default.fileExists(atPath: "/Applications/ProPresenter.app") { let r = Process(), o = Pipe(); r.executableURL = URL(fileURLWithPath: "/usr/bin/python3"); r.arguments = ["-I", URL(fileURLWithPath: #filePath).deletingLastPathComponent().appendingPathComponent("../../scripts/check-format").path, d.b.saved!.path]; r.standardOutput = o; try r.run(); let said = String(decoding: o.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self); r.waitUntilExit(); #expect(r.terminationStatus == 0, "\(said)") }
    }
    @Test func kept() async throws {
        let d = try await Desk(windowed: false); defer { d.close() }
        d.b.fields.type("ин 3 16", in: .book); d.b.show(); d.b.save(); #expect(d.b.saved?.lastPathComponent == "Հովհաննես 3-16.pro"); #expect(d.b.problem == nil)
        #expect(d.b.open("Մարկոս 4:1–3")); #expect(d.chosen == "Մարկոս 4:1–3"); #expect(!d.b.open("Nothing 1")); #expect(d.b.sample != nil)
        // The next start opens where the last one ended, and another translation keeps the place.
        d.m.settings.save(); let again = InterchangeModel(d.s.context()); await again.bible.start(); #expect(again.bible.title(again.bible.spot) == "Հովհաննես 3:16")
        await d.b.use(first: try await d.m.shelf.add(Bible(name: "Other", language: "hy", books: [.init(code: "MRK", name: "Marcos", chapters: (1...5).map { k in (1...9).map { .init($0, "other \(k) \($0)") } })]), source: "y").info.id); #expect(d.chosen == "Marcos 4:1–3"); d.b.show(); #expect(d.onScreen == "other 4 1 other 4 2 other 4 3\nMarcos 4:1–3")
        d.m.shelf.discard = { try? FileManager.default.removeItem(at: $0) }; await d.b.remove(try #require(d.b.first?.info)); #expect(d.b.first?.info.name == "Garden Text"); await d.b.remove(try #require(d.b.first?.info)); #expect(d.b.first == nil && d.b.verses.isEmpty)
    }
}

/// Draws the output of a copy of a workspace (AMVON_BIBLE_LOOK) with a verse on it into AMVON_BIBLE_PNG. AMVON_BIBLE_OWN: in a look of its own, “as it is” or “whole”, “upper”, “lower”.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_BIBLE_LOOK"] != nil)) @MainActor struct BibleOnTheScreen {
    @Test(.timeLimit(.minutes(1))) func picture() async throws {
        let env = ProcessInfo.processInfo.environment, c = AppContext(workspace: Workspace(root: URL(fileURLWithPath: env["AMVON_BIBLE_LOOK"]!))), m = InterchangeModel(c), size = CGSize(width: 960, height: 540)
        let out = OutputCompositor(context: c, screenID: c.workspace.screens.items.first { !$0.isStage }!.id); out.resize(to: size, scale: 1); let frames = try #require(FrameRenderer(out.root, size: size))
        await m.bible.start(); if let p = env["AMVON_BIBLE_OWN"] { m.bible.look.use(true); if let p = ScriptureLook.Place.allCases.first(where: { "\($0)" == p }) { m.bible.look.arrange(p) } }
        m.bible.fields.type(env["AMVON_BIBLE_VERSE"] ?? "ин 3 16", in: .book); m.bible.show(); let s = try #require(c.live.slide?.slide)
        print("SLIDE", s.size, s.elements.map { ($0.name, $0.isHidden, $0.frame, Plain.text($0).count) }, "theme", m.lookTheme?.theme ?? "none", m.ws.themeSlide(m.lookTheme)?.elements.map { ($0.name, $0.isTextBox, $0.frame) } ?? [])
        for _ in 0..<10 { out.refresh(animated: true); try await Task.sleep(for: .milliseconds(100)) }
        // How long the keys take, with the real text.
        let clock = ContinuousClock(); func ms(_ f: () -> Void) -> String { "\(clock.measure(f) / .milliseconds(1))".prefix(5) + " ms" }
        let typed = "иоанна".indices.map { i in ms { m.bible.fields.type(String("иоанна"[...i]), in: .book) } }
        m.bible.fields.type("пс 119 1", in: .book); let first = ms { m.bible.show() }; m.bible.fields.type("пс 119 90", in: .book); let again = ms { m.bible.show() }, next = (0..<5).map { _ in ms { m.bible.step(1) } }, other = ms { m.bible.fields.type("быт 1 1", in: .book); m.bible.show() }
        print("TIMES letters", typed, "longest chapter", first, "same chapter", again, "next", next, "another book", other)
        let i = try #require(frames.image(at: CACurrentMediaTime() + 2)); try NSBitmapImageRep(cgImage: i).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: env["AMVON_BIBLE_PNG"]!))
    }
}
