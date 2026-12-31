import AppKit
import Core
import DragRig
import ProFormat
import Render
import SwiftUI
import Testing
@testable import Interchange

/// The look of verses: the words and the reference, each on its own.
@Suite(.serialized) @MainActor struct BibleLooks {
    typealias Desk = BiblePages.Desk
    private static let red = ProColor(1, 0, 0), green = ProColor(0, 1, 0)
    /// A screen whose style keeps one box out of the picture and the other at the top.
    func dress(_ d: Desk) throws -> UUID {
        var theme = ProTheme(), one = ProTheme.Slide(raw: WireMessage()); one.name = "Songs"; one.slide = BiblePages.style(BiblePages.oneSeen); theme.slides = [one]
        let folder = d.c.workspace.themesURL.appendingPathComponent("Songs"); try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true); try theme.encoded().write(to: folder.appendingPathComponent("Theme"))
        let screen = try #require(d.c.workspace.screens.items.first { !$0.isStage }).id; var look = LookSpec(name: "Songs"), s = LookSpec.Screen(); s.theme = ThemeReference(theme: "Songs", slideID: try #require(d.c.workspace.theme("Songs")).slides[0].id); look.screens[screen] = s
        d.c.workspace.looks.items = [look]; d.c.live.lookID = look.id; d.c.live.slideTransition = Core.Transition(.cut)
        return screen
    }
    private func element(_ d: Desk, _ name: String) -> ProElement? { d.c.live.slide?.slide.elements.first { $0.name == name } }

    @Test func eachPartOnItsOwn() throws {
        let style = BiblePages.style(BiblePages.oneSeen), s = ScriptureLook.standard(on: ProSize(1920, 1080), like: style)
        let v = try #require(ScriptureLook.index(.verse, in: s)), r = try #require(ScriptureLook.index(.reference, in: s))
        // It begins in the place and the font of the style, the reference smaller and under the words.
        let a = s.elements[v].frame, b = s.elements[r].frame; #expect(a.x == 90 && a.y == 0 && a.width == 1735 && b.x == 90 && b.width == 1735); #expect(a.y + a.height <= b.y && b.y + b.height <= 451)
        #expect(ScriptureLook.style(s.elements[v]).family == ScriptureLook.style(s.elements[r]).family && ScriptureLook.style(s.elements[v]).size > ScriptureLook.style(s.elements[r]).size); #expect(s.elements[v].id != s.elements[r].id)
        var e = s.elements[r]
        ScriptureLook.setFont(&e, family: "Georgia", size: 40, bold: false, italic: true); ScriptureLook.setColor(&e, Self.red); ScriptureLook.setCapitals(&e, true); ScriptureLook.setParagraph(&e) { $0.alignment = .right; $0.lineHeightMultiple = 1.2 }; ScriptureLook.setShadow(&e, true)
        #expect(ScriptureLook.style(e) == .init(family: "Georgia", size: 40, bold: false, italic: true, color: Self.red, alignment: .right, capitals: true, lines: 1.2)); #expect(e.textShadowEnabled && e.textShadow.opacity > 0); #expect(RichText.plain(e) == "Reference")
        ScriptureLook.setCapitals(&e, false); ScriptureLook.setFont(&e, bold: true); #expect(ScriptureLook.style(e).bold && ScriptureLook.style(e).italic && !ScriptureLook.style(e).capitals)
        // Without any style there is a plain one on the whole screen.
        let plain = ScriptureLook.standard(on: ProSize(1280, 720), like: nil); #expect(plain.size == ProSize(1280, 720) && plain.elements.map(\.name) == ["Verse", "Reference"]); #expect(plain.elements[1].frame.y > 500 && plain.elements[1].frame.y + plain.elements[1].frame.height < 720)
    }
    @Test func onTheScreen() async throws {
        let d = try await Desk(windowed: false); defer { d.close() }
        let screen = try dress(d), size = CGSize(width: 480, height: 270), out = OutputCompositor(context: d.c, screenID: screen); out.resize(to: size, scale: 1); let frames = try #require(FrameRenderer(out.root, size: size))
        /// Rows with this colour in them.
        func rows(_ want: (NSColor) -> Bool) throws -> ClosedRange<Int>? {
            out.refresh(animated: false); let r = NSBitmapImageRep(cgImage: try #require(frames.image(at: CACurrentMediaTime())))
            let y = (0..<r.pixelsHigh).filter { y in stride(from: 0, to: r.pixelsWide, by: 2).contains { r.colorAt(x: $0, y: y).map(want) == true } }; return y.isEmpty ? nil : y.first!...y.last!
        }
        func isRed(_ c: NSColor) -> Bool { c.redComponent > 0.6 && c.greenComponent < 0.3 }; func isGreen(_ c: NSColor) -> Bool { c.greenComponent > 0.6 && c.redComponent < 0.3 }; func isLight(_ c: NSColor) -> Bool { c.brightnessComponent > 0.6 }
        d.b.fields.type("ин 3 16", in: .book); d.b.show(); #expect(d.c.live.slide?.slide.elements.count == 1); #expect(try #require(try rows(isLight)).upperBound <= 112)
        // The verse on air changes at once, and its reference leaves the words.
        let look = d.b.look; look.use(true); #expect(d.c.live.scriptureLook != nil && d.c.live.slide?.slide.elements.count == 2 && d.b.air?.spot.verses == 16...16); let stamp = d.c.live.slide?.stamp
        look.arrange(.whole); look.edit(.verse) { ScriptureLook.setColor(&$0, Self.red) }; look.edit(.reference) { ScriptureLook.setColor(&$0, Self.green) }
        let words = try #require(try rows(isRed)), name = try #require(try rows(isGreen)); #expect(words.lowerBound > 20 && words.upperBound < 212 && name.lowerBound > 215 && name.upperBound < 250); #expect(try rows { isLight($0) && !isRed($0) && !isGreen($0) && $0.blueComponent > 0.5 } == nil)
        // One part moves, the other stays. Nothing has to be shown again.
        look.edit(.reference) { $0.frame.y = 10 }; #expect(try #require(try rows(isGreen)).upperBound < 35); #expect(try rows(isRed) == words); #expect(d.c.live.slide?.stamp == stamp)
        look.edit(.verse) { ScriptureLook.setFont(&$0, size: 40) }; #expect(try #require(try rows(isRed)).count < words.count); #expect(try #require(try rows(isGreen)).upperBound < 35)
        // The next verse wears it as well, songs do not.
        d.b.step(1); #expect(d.b.air?.spot.verses == 17...17 && element(d, "Reference").map(Plain.text) == "Հովհաննես 3:17"); #expect(try rows(isRed) != nil && rows(isGreen) != nil)
        d.c.live.slide?.fits = false; #expect(try rows(isRed) == nil && rows(isGreen) == nil); d.c.live.slide?.fits = true
        look.use(false); #expect(d.c.live.scriptureLook == nil && d.c.live.slide?.slide.elements.count == 1); #expect(try rows(isRed) == nil && rows(isGreen) == nil); #expect(try #require(try rows(isLight)).upperBound <= 112)
        look.use(true); #expect(try rows(isRed) != nil, "the look was kept meanwhile")
    }
    @Test func referenceOnAndOff() async throws {
        let long = String(repeating: "Over the river and under the trees we go. ", count: 12), d = try await Desk(Bible(name: "Long", abbreviation: "L", language: "hy", books: [.init(code: "JHN", name: "Հովհաննես", chapters: [[.init(1, long), .init(2, "Short")]])]), windowed: false); defer { d.close() }
        d.b.look.use(true); d.b.fields.type("ин 1 1", in: .book); d.b.show(); #expect(d.b.air?.parts == 2 && element(d, "Reference").map(Plain.text) == "Հովհաննես 1:1")
        d.b.options.addsTranslation = true; d.b.renew(); #expect(element(d, "Reference").map(Plain.text) == "Հովհաննես 1:1 (L)")
        d.b.options.reference = .none; d.b.renew(); #expect(element(d, "Reference") == nil && d.b.air?.part == 1)
        // A change of the look in the middle of a long verse does not lose its second part.
        d.b.look.edit(.verse) { ScriptureLook.setFont(&$0, size: 50) }; d.b.step(1); #expect(d.b.air?.part == 2 && d.b.air?.spot.verses == 1...1 && d.b.spot.verses == 1...1); d.b.step(1); #expect(d.b.air?.spot.verses == 2...2)
        d.b.step(-1); #expect(d.b.air?.part == 2)
    }
    @Test func kept() async throws {
        let d = try await Desk(windowed: false); defer { d.close() }
        #expect(d.c.live.scriptureLook == nil && !d.b.look.isOwn); d.b.options.versesPerSlide = 2
        d.b.look.use(true); d.b.look.edit(.reference) { ScriptureLook.setColor(&$0, Self.green) }
        for _ in 0..<100 where d.b.options.look != d.b.look.slide?.raw.encoded() { try await Task.sleep(for: .milliseconds(20)) }
        d.m.settings.save(); let c = d.s.context(), again = InterchangeModel(c); #expect(again.bible.look.isOwn && again.bible.look.slide == d.b.look.slide); #expect(c.live.scriptureLook == d.b.look.slide)
        // Settings written before there was a look.
        var old = try #require(JSONSerialization.jsonObject(with: JSONEncoder().encode(d.b.options)) as? [String: Any]); #expect(old.removeValue(forKey: "look") != nil && old.removeValue(forKey: "usesLook") != nil)
        let o = try JSONDecoder().decode(ScriptureOptions.self, from: JSONSerialization.data(withJSONObject: old)); #expect(o.versesPerSlide == 2 && o.look == nil && o.usesLook == nil)
        d.b.look.startOver(); #expect(d.b.look.element(.reference).map { ScriptureLook.style($0).color } == .white)
    }
    @Test func filesAndExport() async throws {
        let d = try await Desk(windowed: false); defer { d.close() }
        d.b.look.use(true); d.b.look.edit(.verse) { ScriptureLook.setColor(&$0, Self.red) }
        d.b.fields.type("ин 3 16", in: .book); d.b.save(); let u = try #require(d.b.saved), p = try ProPresentation(data: Data(contentsOf: u)), s = try #require(p.cues[0].slide); #expect(p.isScripture)
        // ProPresenter shows the file the same way: the look is in it.
        #expect(s.elements.map(\.name) == ["Original", "Reference"] && s.elements.map { ScriptureLook.style($0).color } == [Self.red, .white] && s.elements[0].frame == d.b.look.element(.verse)?.frame && s.elements[1].frame == d.b.look.element(.reference)?.frame)
        // A later change reaches it on the screens and in an export.
        d.b.look.edit(.verse) { ScriptureLook.setColor(&$0, Self.green) }; let e = Exporter.slides(p, theme: nil, verses: d.c.live.scriptureLook); #expect(ScriptureLook.style(e[0].slide.elements[0]).color == Self.green); let song = sample(); #expect(Exporter.slides(song, theme: nil, verses: d.c.live.scriptureLook)[0].slide == Exporter.slides(song, theme: nil)[0].slide)
        if FileManager.default.fileExists(atPath: "/Applications/ProPresenter.app") { let r = Process(), o = Pipe(); r.executableURL = URL(fileURLWithPath: "/usr/bin/python3"); r.arguments = ["-I", URL(fileURLWithPath: #filePath).deletingLastPathComponent().appendingPathComponent("../../scripts/check-format").path, u.path]; r.standardOutput = o; r.standardError = o; try r.run(); let t = String(decoding: o.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self); r.waitUntilExit(); #expect(r.terminationStatus == 0, "\(t.suffix(400))") }
    }
    @Test func fromTheSlideEditor() throws {
        var s = ScriptureLook.standard(on: ProSize(1920, 1080), like: nil)
        var bar = ProElement(name: "Line", frame: ProRect(0, 800, 1920, 4)); bar.fillEnabled = true; s.elements.insert(bar, at: 0); s.drawsBackground = true; s.background = Self.red; s.elements.removeAll { $0.name == "Reference" }
        let look = ScriptureLook.repaired(s, on: s.size); #expect(look.elements.map(\.name) == ["Line", "Verse", "Reference"]); #expect(ScriptureLook.repaired(look, on: s.size) == look)
        // Shapes and background go under the words once, however often the look is put on.
        var b = DeckBuilder(); b.look = look; var slide = Scripture.cue(.init(title: "t", texts: ["words", "other words"], references: ["Here 1:1", "There 1:1"]), { var o = ScriptureOptions(); o.reference = .box; return o }(), b).slide!
        for _ in 0..<2 { slide = Theming.scripture(look, to: slide); #expect(slide.elements.map(\.name) == ["Line", "Original", "Armenian", "Reference"]); #expect(slide.drawsBackground && slide.background == Self.red) }
        // Two translations share the place of the verse, one above the other.
        let v = look.elements[1].frame, x = slide.elements[1].frame, y = slide.elements[2].frame; #expect(x.y == v.y && x.y + x.height < y.y && abs(y.y + y.height - v.y - v.height) < 1); #expect(Plain.text(slide.elements[3]) == "Here 1:1 · There 1:1" && slide.elements[3].frame == look.elements[2].frame)
        #expect(slide.elements[1...3].allSatisfy { $0.textScaling == .fontDown })
    }
    @Test func besideThePage() async throws {
        let d = try await Desk(); defer { d.close() }
        d.b.editsLook = true; await d.settle(); #expect(!d.b.look.isOwn); d.b.look.use(true); await d.settle()
        // The fields go on working while the look is open, and the picture follows the chosen verse.
        d.keys("ин⇥3⇥16↩"); #expect(d.c.live.slide?.slide.elements.last.map(Plain.text) == "Հովհաննես 3:16"); #expect(d.b.sample?.elements.first.map(Plain.text) == "Հովհաննես line 3 16 by the river"); #expect(d.b.sample?.elements.first?.frame == d.b.look.element(.verse)?.frame)
        d.b.look.part = .reference; await d.settle(); d.b.options.reference = .none; await d.settle(); #expect(d.b.sample?.elements.count == 1); d.b.editsLook = false; await d.settle()
    }
    @Test func arranging() async throws {
        let d = try await Desk(windowed: false); defer { d.close() }; let l = d.b.look; l.use(true)
        for p in ScriptureLook.Place.allCases { l.arrange(p); let v = try #require(l.element(.verse)).frame, r = try #require(l.element(.reference)).frame; #expect(v.y + v.height <= r.y && r.y + r.height <= 1080 && v.x == r.x, "\(p)") }
        #expect(try #require(l.element(.verse)).frame.y > 540)
    }
    /// ⌘Z takes back what was done to the look, in one step for whatever was dragged, and nothing else.
    @Test func undo() async throws {
        let d = try await Desk(windowed: false); defer { d.close() }; let l = d.b.look, u = l.undo.lists
        let song = try d.c.documents.create(named: "Song", in: d.c.workspace.libraries[0]); song.edit("Name") { $0.name = "Other" }; d.c.documents.current = song
        d.b.fields.type("ин 3 16", in: .book); d.b.show(); l.use(true); u.endEvent(); let first = l.slide
        for x in 1...5 { l.edit(.verse, "Place", goesOn: true) { $0.frame.x = Double(x) } }; u.endEvent(); l.edit(.verse, "Capitals") { ScriptureLook.setCapitals(&$0, true) }; u.endEvent(); l.arrange(.lower); u.endEvent()
        l.option("Reference", \.reference).wrappedValue = .none; u.endEvent(); #expect(element(d, "Reference") == nil)
        u.undo(); u.endEvent(); #expect(d.b.options.reference != .none && element(d, "Reference") != nil, "on the screen too")
        u.undo(); u.endEvent(); #expect(l.element(.verse)?.frame.x == 5); u.undo(); u.endEvent(); #expect(ScriptureLook.style(try #require(l.element(.verse))).capitals == false); u.undo(); u.endEvent(); #expect(l.slide == first)
        u.redo(); u.endEvent(); #expect(l.element(.verse)?.frame.x == 5 && d.c.live.scriptureLook == l.slide)
        // Starting over says so and can be taken back there; the song is as it was.
        l.startOver(); #expect(l.element(.verse)?.frame == first.flatMap { ScriptureLook.index(.verse, in: $0).map { n in first!.elements[n].frame } } && d.c.ui.notices.current?.button == "Undo"); u.endEvent(); d.c.ui.notices.current?.action?(); u.endEvent(); #expect(l.element(.verse)?.frame.x == 5 && d.c.ui.notices.current == nil)
        while u.canUndo { u.undo(); u.endEvent() }; #expect(!l.isOwn && d.c.live.scriptureLook == nil && song.content.name == "Other" && song.undo.canUndo)
    }
    /// ⌘Z in the window over the page reaches the look and not the song. (A real sheet would come onto the screen, so it stands in a window of its own here.)
    @Test func theWindowHasAnUndo() async throws {
        let d = try await Desk(windowed: false), l = d.b.look; defer { d.close() }; l.use(true); l.undo.lists.endEvent()
        let r = InputRig(BibleLookSheet(d.b, fitting: CGSize(width: 1200, height: 760)), CGSize(width: 1152, height: 736)); defer { r.close() }; await r.rest(200)
        // The box of the verse is pulled, then Escape lets go of it.
        let x = try #require(l.element(.verse)).frame.x; await r.drag(from: CGPoint(x: 400, y: 250), to: CGPoint(x: 440, y: 250)); #expect(try #require(l.element(.verse)).frame.x > x + 20)
        await r.key(123, "\u{F702}", [.numericPad, .function]); let moved = try #require(l.element(.verse)).frame.x; await r.key(53, "\u{1B}"); await r.key(123, "\u{F702}", [.numericPad, .function]); #expect(l.element(.verse)?.frame.x == moved)
        l.undo.lists.endEvent(); while l.undo.lists.canUndo, l.element(.verse)?.frame.x != x { r.undo(); l.undo.lists.endEvent() }; #expect(l.isOwn && l.element(.verse)?.frame.x == x)
    }
    /// Every option of the slides is on the screen at once.
    @Test func optionsAtOnce() async throws {
        let d = try await Desk(windowed: false), b = d.b; defer { d.close() }; func words() -> String { d.onScreen ?? "" }
        b.fields.type("ин 3 16", in: .book); b.show(); #expect(words() == "Հովհաննես line 3 16 by the river\nՀովհաննես 3:16")
        b.bind(\.numbers).wrappedValue = true; #expect(words().hasPrefix("16 Հովհաննես")); b.bind(\.addsTranslation).wrappedValue = true; #expect(words().hasSuffix("3:16 (GT)")); b.bind(\.reference).wrappedValue = .none; #expect(!words().contains("\n"))
        b.bind(\.versesPerSlide).wrappedValue = 2; #expect(words().contains("16 ") && words().contains("17 ") && b.spot.verses == 16...17 && b.air?.spot == b.spot); b.bind(\.newLines).wrappedValue = true; #expect(words().contains("\n17 "))
        b.clear(); b.bind(\.numbers).wrappedValue = false; #expect(d.c.live.slide == nil, "nothing comes to the screen by itself")
    }
    /// Letters that must not get smaller: the verse goes on to the next slide, and no word is lost.
    @Test func whatDoesNotFitGoesOn() async throws {
        let long = (1...70).map { "word\($0)" }.joined(separator: " "), d = try await Desk(Bible(name: "Long", language: "hy", books: [.init(code: "JHN", name: "Հովհաննես", chapters: [[.init(1, long), .init(2, "Short")]])]), windowed: false); defer { d.close() }
        d.b.options.longest = 0; let l = d.b.look; l.use(true); l.arrange(.lower); func words() -> String { element(d, "Original").map(Plain.text) ?? "" }
        d.b.fields.type("ин 1 1", in: .book); d.b.show(); #expect(d.b.air?.parts == 1 && words() == long)
        // A change that needs no other division does not touch the slide on air.
        let stamp = d.c.live.slide?.stamp; l.edit(.verse) { TextFit.edit(&$0) { $0.setSmallest(12) } }; d.b.refit(); l.edit(.verse) { ScriptureLook.setColor(&$0, Self.red) }; d.b.refit(); #expect(d.c.live.slide?.stamp == stamp)
        l.edit(.verse) { TextFit.edit(&$0) { $0.setSmallest(70) } }; d.b.refit(); let parts = try #require(d.b.air?.parts); #expect(parts > 1 && parts < 9 && d.b.air?.part == 1 && d.b.slides.sample(d.b.spot)?.parts == parts)
        // Every part fits its box on the screen, and together they are the whole verse.
        var said: [String] = []
        for k in 1...parts { #expect(d.b.air?.part == k); said.append(words()); let on = Theming.scripture(try #require(d.c.live.scriptureLook), to: try #require(d.c.live.slide?.slide)); #expect(on.elements.filter(\.isTextBox).allSatisfy { !RichText.overflows($0) } && TextFit.shown(on.elements.first { $0.name == "Original" }!) >= 69.9); d.b.step(1) }
        #expect(said.joined(separator: " ") == long && words() == "Short"); #expect(d.b.extreme(longest: true).verses == 1...1 && d.b.extreme(longest: false).verses == 2...2)
        // A fixed size works the same. A box too low for one line divides nothing.
        l.edit(.verse) { TextFit.edit(&$0) { $0.fills = false; $0.size = 40 } }; d.b.fields.type("ин 1 1", in: .book); d.b.show(); let fixed = try #require(d.b.air?.parts); #expect(fixed >= 1 && fixed <= parts)
        l.edit(.verse) { TextFit.edit(&$0) { $0.size = 900 } }; d.b.show(); #expect(d.b.air?.parts == 1); l.edit(.verse) { TextFit.edit(&$0) { $0.fills = true; $0.setLargest(nil) } }; d.b.show(); #expect(d.b.air?.parts == 1)
        // Saved files are divided in the same way.
        l.edit(.verse) { TextFit.edit(&$0) { $0.setSmallest(70) } }; d.b.save(); #expect(try ProPresentation(data: Data(contentsOf: try #require(d.b.saved))).cues.count == parts)
    }
    @Test func longChaptersStayQuick() async throws {
        let verse = "Over the river and under the trees we go, and nobody knows how far it is to the end of the road. ", d = try await Desk(Bible(name: "Long", language: "hy", books: [.init(code: "PSA", name: "Սաղմոս", chapters: [(1...176).map { .init($0, String(repeating: verse, count: 1 + $0 % 3)) }])]), windowed: false); defer { d.close() }
        let l = d.b.look; l.use(true); l.arrange(.upper); l.edit(.verse) { TextFit.edit(&$0) { $0.fills = false; $0.size = 90 } }
        d.b.fields.type("սաղմոս 1 1", in: .book); let t = ContinuousClock().measure { d.b.show() }; print("LONGEST CHAPTER, FIXED SIZE", t); #expect(d.b.air != nil && t < .seconds(1.5))
    }
    @Test func theWindow() async throws {
        let d = try await Desk(windowed: false); defer { d.close() }; d.b.fields.type("ин 3 16", in: .book)
        for (n, own, part, set) in [("window-screen", false, ScriptureLook.Part.verse, { (_: inout TextFit) in }), ("window-verse", true, .verse, { $0.setSmallest(60) }), ("window-reference", true, .reference, { $0.fills = false })] as [(String, Bool, ScriptureLook.Part, (inout TextFit) -> Void)] {
            d.b.look.use(own); d.b.look.part = part; if own { d.b.look.edit(part) { TextFit.edit(&$0, set) } }
            let v = NSHostingView(rootView: BibleLookSheet(d.b, fitting: CGSize(width: 1200, height: 760))); v.frame.size = v.fittingSize; for _ in 0..<6 { v.layoutSubtreeIfNeeded(); try await Task.sleep(for: .milliseconds(80)) }
            #expect(v.fittingSize == CGSize(width: 1152, height: 736), "\(n)")
            if let dir = ProcessInfo.processInfo.environment["AMVON_PICTURES"] { let r = try #require(v.bitmapImageRepForCachingDisplay(in: v.bounds)); v.cacheDisplay(in: v.bounds, to: r); try r.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: dir).appendingPathComponent(n + ".png")) }
        }
        #expect(BibleLookSheet(d.b, fitting: CGSize(width: 300, height: 200)).size == CGSize(width: 880, height: 560))
    }
}
