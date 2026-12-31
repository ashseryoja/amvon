import AppKit
import Core
import ProFormat
import Render
import SwiftUI
import Testing
@testable import Interchange

/// Several places gathered on the Bible page and copied as slides for a song.
@Suite(.serialized) @MainActor struct BiblePicks {
    typealias Desk = BiblePages.Desk
    typealias Spot = BiblePlace
    private func board() -> NSPasteboard { NSPasteboard(name: .init("amvon-test-\(UUID())")) }
    private func titles(_ d: Desk) -> [String] { d.b.picks?.map(d.b.title) ?? [] }
    private func key(_ d: Desk, _ code: UInt16, _ m: NSEvent.ModifierFlags) -> NSEvent { NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: m, timestamp: 0, windowNumber: d.w.windowNumber, context: nil, characters: "ц", charactersIgnoringModifiers: "ц", isARepeat: false, keyCode: code)! }

    @Test func neighboursMakeOnePlace() {
        func s(_ v: ClosedRange<Int>, _ c: Int = 3, _ b: String = "JHN") -> Spot { Spot(book: b, chapter: c, verses: v) }
        var l: [Spot] = []; func t(_ x: Spot) -> [Spot] { l = l.toggled(x); return l }
        #expect(t(s(16...16)) == [s(16...16)]); #expect(t(s(1...1, 1, "GEN")) == [s(16...16), s(1...1, 1, "GEN")]); #expect(t(s(18...18)).count == 3)
        #expect(t(s(17...17)) == [s(16...18), s(1...1, 1, "GEN")]); #expect(l.has(s(16...17)) && !l.has(s(16...19)) && !l.has(s(16...16, 4)))
        // Out of the middle, off an end, and a longer piece over what is there.
        #expect(t(s(17...17)) == [s(16...16), s(18...18), s(1...1, 1, "GEN")]); #expect(t(s(14...20)) == [s(14...20), s(1...1, 1, "GEN")]); #expect(t(s(14...15)) == [s(16...20), s(1...1, 1, "GEN")]); #expect(t(s(16...20)) == [s(1...1, 1, "GEN")]); #expect(t(s(1...1, 1, "GEN")).isEmpty)
    }
    @Test func gatheredByTheKeyboard() async throws {
        let d = try await Desk(), p = board(); defer { d.close(); p.releaseGlobally() }
        d.b.options.reference = .after; d.b.gather(true); #expect(d.b.picks == []); #expect(d.b.fields.entry == .book)
        d.keys("ин 3 16↩"); #expect(titles(d) == ["Հովհաննես 3:16"]); #expect(d.b.fields.entry == .book && d.c.live.slide == nil, "nothing goes to the screen")
        d.keys("ис 53 5↩ин⇥3⇥17↩"); #expect(titles(d) == ["Հովհաննես 3:16–17", "Եսայի 53:5"]); #expect(d.b.fields.entry == .verse); d.keys("↓↩"); #expect(titles(d)[0] == "Հովհաննես 3:16–18")
        d.keys("↩"); #expect(titles(d)[0] == "Հովհաննես 3:16–17", "once more takes it out"); d.keys("99↩"); #expect(titles(d).count == 2)
        // Command-C by its place on the keyboard; the field with its whole text chosen does not get in the way.
        let keys = BibleKeys(d.b); d.keys("⎋"); #expect(!keys.take(key(d, 8, [.command, .shift]), board: p) && !keys.take(key(d, 9, .command), board: p)); #expect(keys.take(key(d, 8, .command), board: p))
        #expect(d.b.picks == nil && d.b.copied == 3); let clip = try #require(SlideClip.read(p)); #expect(clip.count == 3 && clip.cues.allSatisfy(\.isScripture)); #expect(clip.cues.map { $0.label?.text } == ["Հովհաննես 3:16", "Հովհաննես 3:17", "Եսայի 53:5"])
        #expect(p.string(forType: .string) == "Հովհաննես line 3 16 by the river Հովհաննես line 3 17 by the river\nՀովհաննես 3:16–17\n\nԵսայի line 53 5 by the river\nԵսայի 53:5")
        d.keys("↓"); #expect(d.b.copied == nil); #expect(d.c.live.slide == nil)
        // As before afterwards; Escape in the first field ends gathering too.
        d.keys("⎋ин 3 16↩"); #expect(d.onScreen?.hasPrefix("Հովհաննես line 3 16") == true); let on = d.onScreen; d.b.gather(true); d.keys("↓↩"); #expect(d.onScreen == on && titles(d) == ["Հովհաննես 3:17"]); d.keys("⎋⎋"); #expect(d.b.picks == nil)
    }
    @Test func commandClickNeedsNoButton() async throws {
        let d = try await Desk(), p = board(); defer { d.close(); p.releaseGlobally() }
        d.b.fields.type("ин 3 1", in: .book); d.b.click(verse: 5); #expect(d.b.picks == nil && d.chosen == "Հովհաննես 3:5", "a plain click only chooses")
        // What was chosen before comes along, as in every list.
        d.b.click(verse: 16, .command); #expect(titles(d) == ["Հովհաննես 3:5", "Հովհաննես 3:16"]); d.b.click(verse: 20, .command); d.b.click(verse: 22, [.command, .shift]); #expect(titles(d) == ["Հովհաննես 3:5", "Հովհաննես 3:16", "Հովհաննես 3:20–22"])
        d.b.fields.type("ис 53 1", in: .book); d.b.click(verse: 5, .command); #expect(titles(d).count == 4); d.b.click(verse: 7); #expect(titles(d).last == "Եսայի 53:7", "from now on a click is enough")
        #expect(BibleKeys(d.b).take(key(d, 8, .command), board: p)); #expect(SlideClip.read(p)?.count == 7 && d.b.picks == nil)
        // What was copied stays out of the next choice. The same verse once more takes it out, and with the last one everything is as before.
        d.b.click(verse: 5, .command); #expect(titles(d) == ["Եսայի 53:5"]); d.b.click(verse: 5, .command); #expect(d.b.picks == nil && d.c.live.slide == nil)
        // A verse that only came with its chapter was chosen by nobody. ⌘-click on the chosen verse itself begins with it.
        d.b.choose(chapter: 10); d.b.click(verse: 4, .command); #expect(titles(d) == ["Եսայի 10:4"]); d.b.gather(false); d.b.click(verse: 8); d.b.click(verse: 8, .command); #expect(titles(d) == ["Եսայի 10:8"]); d.b.gather(false)
        d.b.click(verse: 3); d.b.click(verse: 6, [.command, .shift]); #expect(titles(d) == ["Եսայի 10:3–6"]); d.b.gather(false); d.b.fields.type("ин 3 16", in: .book); d.b.click(verse: 18, .command); #expect(titles(d) == ["Հովհաննես 3:16", "Հովհաննես 3:18"]); d.b.gather(false)
        d.b.fields.find("river"); try await found(d); d.b.click(d.b.words.hits[2]); #expect(d.b.picks == nil); d.b.click(d.b.words.hits[4], .command); #expect(d.b.picks?.count == 2)
    }
    private func found(_ d: Desk) async throws { for _ in 0..<300 where d.b.words.isRunning { try await Task.sleep(for: .milliseconds(10)) } }
    /// Keys pressed before the search is over mean what was typed, not what was found for the letters before.
    @Test func returnWaitsForTheSearch() async throws {
        let d = try await Desk(); defer { d.close() }; let words = d.b.words
        d.b.fields.find("river"); #expect(words.isRunning && words.hits.isEmpty); try await found(d); #expect(words.hits.first?.id == "GEN.1.1")
        d.keys(" 16↩"); #expect(d.c.live.slide == nil && words.hits.first?.id == "GEN.1.1", "still those of before"); try await found(d); #expect(d.onScreen?.hasPrefix("Ծննդոց line 1 16 by") == true)
        // The arrows wait as well, and Escape or another letter takes it all back.
        d.keys("⎋"); d.b.fields.find("river 2"); d.keys("↓↩"); try await found(d); #expect(words.chosen == 1 && d.b.spot == BiblePlace(book: words.hits[1].book, chapter: words.hits[1].address.chapter, verses: words.hits[1].address.verse...words.hits[1].address.verse)); let on = d.onScreen
        d.b.fields.find("river 30"); d.keys("↩⎋"); #expect(!words.isRunning && !d.b.fields.isSearching); d.b.fields.find("river 3"); d.keys("↩1"); try await found(d); #expect(d.onScreen == on && words.hits.first?.id == "GEN.1.31")
    }
    @Test func oneVerseWithoutGathering() async throws {
        let d = try await Desk(), p = board(); defer { d.close(); p.releaseGlobally() }; let keys = BibleKeys(d.b)
        d.keys("ин 3 16-18"); #expect(d.b.fields.copiesVerses && keys.take(key(d, 8, .control), board: p)); #expect(SlideClip.read(p)?.count == 1, "together on one slide, as on the screen"); #expect(p.string(forType: .string)?.hasSuffix("Հովհաննես 3:16–18") == true)
        // Letters chosen in a field are letters; a place that is not there gives nothing.
        (d.w.firstResponder as? NSTextView)?.setSelectedRange(NSRange(location: 0, length: 1)); #expect(!d.b.fields.copiesVerses && !keys.take(key(d, 8, .command), board: p)); d.keys("⎋ин 99"); #expect(!d.b.fields.copiesVerses)
        d.c.ui.mode = "show"; #expect(!keys.take(key(d, 8, .command), board: p))
        d.b.fields.type("ин 3 1", in: .book); d.b.gather(true); for n in 1...5 { d.b.choose(verse: n); d.b.pick() }; d.b.options.versesPerSlide = 2; d.b.copy(to: p); #expect(SlideClip.read(p)?.count == 3)
    }
    /// In a song the slide looks on the screen as it does from the Bible page, and the song as it always did.
    @Test func inASongOnTheScreen() async throws {
        let d = try await Desk(windowed: false), p = board(); defer { d.close(); p.releaseGlobally() }
        let screen = try BibleLooks().dress(d), size = CGSize(width: 480, height: 270), out = OutputCompositor(context: d.c, screenID: screen); out.resize(to: size, scale: 1); let frames = try #require(FrameRenderer(out.root, size: size))
        func picture() throws -> Data { out.refresh(animated: false); let i = try #require(frames.image(at: CACurrentMediaTime())); return try #require(NSBitmapImageRep(cgImage: i).tiffRepresentation) }
        let song = try d.c.documents.create(named: "Song", in: d.c.workspace.libraries[0]); song.edit("Words") { $0 = DeckBuilder().presentation("Song", sections: [("Verse 1", [DeckBuilder().cue(elements: [BiblePages.style(BiblePages.oneSeen).elements[0]])])]) }
        let own = song.content.cues[0]; d.c.commands.show(cue: own.id, in: song); let before = try picture(); #expect(d.c.live.slide?.fits == false)
        for isOwn in [false, true] {
            let look = d.b.look; look.use(isOwn); if isOwn { look.arrange(.lower); look.edit(.verse) { ScriptureLook.setColor(&$0, ProColor(1, 0, 0)) } }
            d.b.fields.type("ин 3 16", in: .book); d.b.show(); let there = try picture(); d.b.copy(to: p)
            let new = try #require(SlideClip.read(p)?.cues.first).copy(); song.edit("Paste") { p in p.cues.append(new); p.groups[0].cueIDs.append(new.id) }
            d.c.commands.show(cue: own.id, in: song); #expect(d.c.live.slide?.nextFits == true); #expect(try picture() == before)
            d.c.commands.run(.nextSlide); #expect(d.c.live.slide?.cueID == new.id && d.c.live.slide?.fits == true); #expect(try picture() == there); #expect(there != before)
            // The file itself has the look of the Bible in it, and so do pictures made from it.
            if isOwn { #expect(ScriptureLook.style(new.slide!.elements[0]).color == ProColor(1, 0, 0) && new.slide!.elements.count == 2); let e = Exporter.slides(song.content, theme: nil, verses: d.c.live.scriptureLook); #expect(e.count == 2 && e[1].slide.elements.count == 2 && e[0].slide == own.slide) }
            song.edit("Remove") { p in p.cues.removeAll { $0.id == new.id }; p.groups[0].cueIDs.removeAll { $0 == new.id } }
        }
    }
    /// Letters that must not get smaller: every part of a long verse comes along.
    @Test func longVersesInParts() async throws {
        let long = (1...70).map { "word\($0)" }.joined(separator: " "), d = try await Desk(Bible(name: "Long", language: "hy", books: [.init(code: "JHN", name: "Հովհաննես", chapters: [[.init(1, long), .init(2, "Short")]])]), windowed: false), p = board(); defer { d.close(); p.releaseGlobally() }
        d.b.options.longest = 0; let l = d.b.look; l.use(true); l.arrange(.lower); l.edit(.verse) { TextFit.edit(&$0) { $0.setSmallest(70) } }; d.b.fields.type("ин 1 1", in: .book); d.b.gather(true); d.b.pick(); d.b.copy(to: p)
        let clip = try #require(SlideClip.read(p)); #expect(clip.count > 1 && d.b.copied == clip.count); #expect(clip.cues.compactMap { $0.slide?.elements.first.map(Plain.text) }.joined(separator: " ") == long); #expect(p.string(forType: .string) == long + "\nՀովհաննես 1:1")
    }
    @Test func thePageWhileGathering() async throws {
        let d = try await Desk(); defer { d.close() }
        d.b.gather(true); await d.settle()
        for t in ["ин 3 16-17", "ис 53 5", "1 кор 13 4-7", "быт 1 1", "ин 3 20"] { d.b.fields.type(t, in: .book); d.b.pick() }; await d.settle(); #expect(d.b.picks?.count == 5 && d.b.picked == [16...17, 20...20])
        d.b.unpick(d.b.picks![1]); #expect(titles(d).count == 4); for x in d.b.picks! { d.b.unpick(x) }; #expect(d.b.picks == nil, "without a place there is nothing to gather"); d.b.gather(true)
        d.b.fields.find("river"); try await Task.sleep(for: .milliseconds(400)); d.keys("↩↓↩"); #expect(d.b.picks?.count == 1 && d.b.picks?[0].verses == 1...2, "found verses can be gathered as well"); await d.settle()
    }
}

/// Real clicks on the page. They take their time, so they run beside each other.
@Suite @MainActor struct BibleClicks {
    typealias Desk = BiblePages.Desk
    /// The page in a window far away from the screen. Clicks carry Command, which macOS lets through to a program that is not in front; the page asks the keyboard itself and sees a plain click.
    @MainActor final class Far {
        let d: Desk, w: NSWindow
        init(_ text: Bible = BiblePages.text, at place: String) async throws {
            d = try await Desk(text, windowed: false); w = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: 1200, height: 760), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false
            d.b.fields.type(place, in: .book); let page = BiblePage(d.m).frame(width: 1200, height: 760)
            if #available(macOS 15, *) { w.contentView = NSHostingView(rootView: page.allowsWindowActivationEvents(true)) } else { w.contentView = NSHostingView(rootView: page) }
            w.orderBack(nil); await settle(400)
        }
        func settle(_ ms: Int = 150) async { w.layoutIfNeeded(); try? await Task.sleep(for: .milliseconds(ms)); w.layoutIfNeeded() }
        /// From the top left. A pause keeps two clicks from being one double click.
        func click(_ x: Double, _ y: Double) async {
            for t in [NSEvent.EventType.leftMouseDown, .leftMouseUp] { w.sendEvent(NSEvent.mouseEvent(with: t, location: CGPoint(x: x, y: 760 - y), modifierFlags: .command, timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: w.windowNumber, context: nil, eventNumber: 1, clickCount: 1, pressure: 1)!); try? await Task.sleep(for: .milliseconds(20)) }
            await settle(Int(NSEvent.doubleClickInterval * 1000) + 100)
        }
        /// The list of verses, and how far it is scrolled.
        var list: NSScrollView { var all: [NSScrollView] = [], q = [w.contentView!]; while !q.isEmpty { let v = q.removeFirst(); if let s = v as? NSScrollView { all.append(s) }; q += v.subviews }; return all.max { $0.frame.width < $1.frame.width }! }
        var top: Double { list.contentView.bounds.minY }
        func close() { w.orderOut(nil); w.contentView = nil; d.close() }
    }
    /// Verses of many lengths, so that a narrower line would break elsewhere.
    static let long = Bible(name: "Long", abbreviation: "L", language: "hy", books: [.init(code: "JHN", name: "Հովհաննես", chapters: (1...3).map { _ in (1...60).map { n in .init(n, (0..<(n * 7 % 31 + 5)).map { "word\($0)" }.joined(separator: " ")) } })])
    @Test func theListStandsStill() async throws {
        let p = try await Far(Self.long, at: "ин 2 30"), b = p.d.b; defer { p.close() }
        let top = p.top, points = [470.0, 170, 700, 300]; var under: [ClosedRange<Int>] = []; #expect(top > 300)
        for y in points { await p.click(560, y); under.append(b.spot.verses); #expect(p.top == top, "\(y)") }; #expect(Set(under).count == 4)
        /// The same verses are under the same points as in the beginning.
        func same(_ n: Int = 4) async -> Bool { for (y, v) in zip(points, under).prefix(n) { await p.click(560, y); if b.spot.verses != v || p.top != top { return false } }; return true }
        // Marks, the slides of a long verse and the way out leave every line where it is.
        b.options.longest = 40; b.renew(); b.show(); await p.settle(); #expect((b.air?.parts ?? 0) > 1 && p.top == top); #expect(await same())
        b.gather(true); await p.settle(); #expect(await same()); #expect(b.picks?.map(\.verses.count).reduce(0, +) == 4); b.gather(false); await p.settle(); #expect(await same(2))
        // By the keyboard as well, as long as the verse is in sight; one far away comes with its surroundings.
        let here = under[0].lowerBound; b.fields.type("\(here - 1)", in: .verse); await p.settle(); #expect(p.top == top && b.spot.verses.lowerBound == here - 1)
        b.fields.type("58", in: .verse); await p.settle(400); let low = p.top; #expect(low > top + 300); b.go(-1); await p.settle(); #expect(p.top == low); for _ in 0..<14 { b.go(-1) }; await p.settle(400); #expect(p.top < low)
        b.fields.type("2", in: .verse); await p.settle(400); #expect(p.top < 40)
    }
    @Test func waysOutOfGathering() async throws {
        let p = try await Far(Self.long, at: "ин 2 1"), b = p.d.b; defer { p.close() }
        for (x, y, place) in [(100.0, 500.0, "under the books"), (266, 500, "under the chapters"), (800, 44, "beside the fields"), (1050, 690, "under the history"), (590, 46, "the button Cancel")] {
            b.gather(true); await p.settle(); await p.click(560, 200); #expect(b.picks?.count == 1, "\(place)"); await p.click(x, y); #expect(b.picks == nil, "\(place)")
            let was = b.spot; await p.click(560, 300); #expect(b.picks == nil && b.spot != was, "a verse is chosen as ever")
        }
        // The same verse once more.
        b.gather(true); await p.settle(); await p.click(560, 200); await p.click(560, 200); #expect(b.picks == nil)
        // Escape from any field, once.
        for e in [BibleFields.Entry.book, .chapter, .verse] { b.gather(true); b.pick(); b.fields.focus(e); #expect(b.fields.press(#selector(NSResponder.cancelOperation(_:)), in: e)); #expect(b.picks == nil) }
        b.gather(true); b.pick(); b.fields.type("99", in: .verse); _ = b.fields.press(#selector(NSResponder.cancelOperation(_:)), in: .verse); #expect(b.picks?.count == 1, "first it forgets what was typed wrong"); _ = b.fields.press(#selector(NSResponder.cancelOperation(_:)), in: .book); #expect(b.picks == nil)
    }
}

/// Puts verses of a copy of a workspace (AMVON_BIBLE_PASTE) into a new presentation “Sample” there, to look at the slides and to check the file.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_BIBLE_PASTE"] != nil)) @MainActor struct VersesInASong {
    @Test func paste() async throws {
        let c = AppContext(workspace: Workspace(root: URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_BIBLE_PASTE"]!))), m = InterchangeModel(c), p = NSPasteboard(name: .init("amvon-test-\(UUID())")); defer { p.releaseGlobally() }
        await m.bible.start(); let song = try c.documents.create(named: "Sample", in: try #require(c.workspace.libraries.first)), b = DeckBuilder()
        m.bible.gather(true); for t in ["ин 3 16-17", "ис 53 5"] { m.bible.fields.type(t, in: .book); m.bible.pick() }; m.bible.copy(to: p); let new = try #require(SlideClip.read(p)).cues.map { $0.copy() }; #expect(new.count == 3)
        let words = ["First line of a song\nand the second line", "Another slide\nof the same song"].map { t in b.cue(b.boxes([("Words", t)])) }
        song.edit("Sample") { $0 = b.presentation("Sample", sections: [("Verse 1", [words[0]] + new + [words[1]])]) }; c.documents.saveAll(); print("SAMPLE", song.url.path)
    }
}
