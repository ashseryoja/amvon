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
    typealias Spot = BibleModel.Spot
    private func board() -> NSPasteboard { NSPasteboard(name: .init("amvon-test-\(UUID())")) }
    private func titles(_ d: Desk) -> [String] { d.b.picks?.map(d.b.title) ?? [] }
    private func key(_ d: Desk, _ code: UInt16, _ m: NSEvent.ModifierFlags) -> NSEvent { NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: m, timestamp: 0, windowNumber: d.w.windowNumber, context: nil, characters: "ц", charactersIgnoringModifiers: "ц", isARepeat: false, keyCode: code)! }

    @Test func neighboursMakeOnePlace() {
        func s(_ v: ClosedRange<Int>, _ c: Int = 3, _ b: String = "JHN") -> Spot { Spot(book: b, chapter: c, verses: v) }
        var l: [Spot] = []; func t(_ x: Spot) -> [Spot] { l = BibleModel.toggled(x, in: l); return l }
        #expect(t(s(16...16)) == [s(16...16)]); #expect(t(s(1...1, 1, "GEN")) == [s(16...16), s(1...1, 1, "GEN")]); #expect(t(s(18...18)).count == 3)
        #expect(t(s(17...17)) == [s(16...18), s(1...1, 1, "GEN")]); #expect(BibleModel.has(s(16...17), l) && !BibleModel.has(s(16...19), l) && !BibleModel.has(s(16...16, 4), l))
        // Out of the middle, off an end, and a longer piece over what is there.
        #expect(t(s(17...17)) == [s(16...16), s(18...18), s(1...1, 1, "GEN")]); #expect(t(s(14...20)) == [s(14...20), s(1...1, 1, "GEN")]); #expect(t(s(14...15)) == [s(16...20), s(1...1, 1, "GEN")]); #expect(t(s(16...20)) == [s(1...1, 1, "GEN")]); #expect(t(s(1...1, 1, "GEN")).isEmpty)
    }
    @Test func gatheredByTheKeyboard() async throws {
        let d = try await Desk(), p = board(); defer { d.close(); p.releaseGlobally() }
        d.b.options.reference = .after; d.b.gather(true); #expect(d.b.picks == []); #expect(d.b.entry == .book)
        d.keys("ин 3 16↩"); #expect(titles(d) == ["Հովհաննես 3:16"]); #expect(d.b.entry == .book && d.c.live.slide == nil, "nothing goes to the screen")
        d.keys("ис 53 5↩ин⇥3⇥17↩"); #expect(titles(d) == ["Հովհաննես 3:16–17", "Եսայի 53:5"]); #expect(d.b.entry == .verse); d.keys("↓↩"); #expect(titles(d)[0] == "Հովհաննես 3:16–18")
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
        d.b.type("ин 3 1", in: .book); d.b.click(verse: 5); #expect(d.b.picks == nil && d.chosen == "Հովհաննես 3:5", "a plain click only chooses")
        d.b.click(verse: 16, .command); #expect(titles(d) == ["Հովհաննես 3:16"], "the verse chosen before stays out"); d.b.click(verse: 20, .command); d.b.click(verse: 22, [.command, .shift]); #expect(titles(d) == ["Հովհաննես 3:16", "Հովհաննես 3:20–22"])
        d.b.type("ис 53 1", in: .book); d.b.click(verse: 5, .command); #expect(titles(d).count == 3); d.b.click(verse: 7); #expect(titles(d).last == "Եսայի 53:7", "from now on a click is enough")
        #expect(BibleKeys(d.b).take(key(d, 8, .command), board: p)); #expect(SlideClip.read(p)?.count == 6 && d.b.picks == nil)
        // The same verse once more takes it out, and with the last one everything is as before.
        d.b.click(verse: 5, .command); d.b.click(verse: 5, .command); #expect(d.b.picks == nil && d.c.live.slide == nil)
        d.b.find("river"); try await Task.sleep(for: .milliseconds(400)); d.b.pick(d.b.hits[2]); d.b.pick(.command); #expect(d.b.picks?.count == 1)
    }
    /// Real clicks on the rows, in a window far away from the screen. With Command they reach a program that is not in front; a plain click would only bring it there.
    @Test func clicksReachTheRows() async throws {
        let d = try await Desk(windowed: false), w = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: 1200, height: 760), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; defer { w.orderOut(nil); w.contentView = nil; d.close() }
        w.contentView = NSHostingView(rootView: BiblePage(d.m).frame(width: 1200, height: 760)); w.orderBack(nil); d.b.type("ин 3 1", in: .book); w.layoutIfNeeded(); try await Task.sleep(for: .milliseconds(300))
        func click(_ y: Double, until ok: () -> Bool) async throws -> Bool {
            for t in [NSEvent.EventType.leftMouseDown, .leftMouseUp] { w.sendEvent(NSEvent.mouseEvent(with: t, location: CGPoint(x: 560, y: 760 - y), modifierFlags: .command, timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: w.windowNumber, context: nil, eventNumber: 1, clickCount: 1, pressure: 1)!); try await Task.sleep(for: .milliseconds(30)) }
            for _ in 0..<40 where !ok() { try await Task.sleep(for: .milliseconds(50)) }; return ok()
        }
        #expect(try await click(400) { d.b.spot.verses.lowerBound > 1 }); d.b.gather(true); try await Task.sleep(for: .milliseconds(600)); #expect(try await click(316) { d.b.picks?.count == 1 })
    }
    @Test func oneVerseWithoutGathering() async throws {
        let d = try await Desk(), p = board(); defer { d.close(); p.releaseGlobally() }; let keys = BibleKeys(d.b)
        d.keys("ин 3 16-18"); #expect(d.b.copiesVerses && keys.take(key(d, 8, .control), board: p)); #expect(SlideClip.read(p)?.count == 1, "together on one slide, as on the screen"); #expect(p.string(forType: .string)?.hasSuffix("Հովհաննես 3:16–18") == true)
        // Letters chosen in a field are letters; a place that is not there gives nothing.
        (d.w.firstResponder as? NSTextView)?.setSelectedRange(NSRange(location: 0, length: 1)); #expect(!d.b.copiesVerses && !keys.take(key(d, 8, .command), board: p)); d.keys("⎋ин 99"); #expect(!d.b.copiesVerses)
        d.c.ui.mode = "show"; #expect(!keys.take(key(d, 8, .command), board: p))
        d.b.type("ин 3 1", in: .book); d.b.gather(true); for n in 1...5 { d.b.choose(verse: n); d.b.pick() }; d.b.options.versesPerSlide = 2; d.b.copy(to: p); #expect(SlideClip.read(p)?.count == 3)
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
            d.b.type("ин 3 16", in: .book); d.b.show(); let there = try picture(); d.b.copy(to: p)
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
        d.b.options.longest = 0; let l = d.b.look; l.use(true); l.arrange(.lower); l.edit(.verse) { TextFit.edit(&$0) { $0.setSmallest(70) } }; d.b.type("ин 1 1", in: .book); d.b.gather(true); d.b.pick(); d.b.copy(to: p)
        let clip = try #require(SlideClip.read(p)); #expect(clip.count > 1 && d.b.copied == clip.count); #expect(clip.cues.compactMap { $0.slide?.elements.first.map(Plain.text) }.joined(separator: " ") == long); #expect(p.string(forType: .string) == long + "\nՀովհաննես 1:1")
    }
    @Test func thePageWhileGathering() async throws {
        let d = try await Desk(); defer { d.close() }
        d.b.gather(true); await d.settle()
        for t in ["ин 3 16-17", "ис 53 5", "1 кор 13 4-7", "быт 1 1", "ин 3 20"] { d.b.type(t, in: .book); d.b.pick() }; await d.settle(); #expect(d.b.picks?.count == 5 && d.b.picked == [16...17, 20...20])
        d.b.unpick(d.b.picks![1]); #expect(titles(d).count == 4); d.b.unpickAll(); #expect(d.b.picks == [])
        d.b.find("river"); try await Task.sleep(for: .milliseconds(400)); d.keys("↩↓↩"); #expect(d.b.picks?.count == 1 && d.b.picks?[0].verses == 1...2, "found verses can be gathered as well"); await d.settle()
    }
}

/// Puts verses of a copy of a workspace (AMVON_BIBLE_PASTE) into a new presentation “Sample” there, to look at the slides and to check the file.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_BIBLE_PASTE"] != nil)) @MainActor struct VersesInASong {
    @Test func paste() async throws {
        let c = AppContext(workspace: Workspace(root: URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_BIBLE_PASTE"]!))), m = InterchangeModel(c), p = NSPasteboard(name: .init("amvon-test-\(UUID())")); defer { p.releaseGlobally() }
        await m.bible.start(); let song = try c.documents.create(named: "Sample", in: try #require(c.workspace.libraries.first)), b = DeckBuilder()
        m.bible.gather(true); for t in ["ин 3 16-17", "ис 53 5"] { m.bible.type(t, in: .book); m.bible.pick() }; m.bible.copy(to: p); let new = try #require(SlideClip.read(p)).cues.map { $0.copy() }; #expect(new.count == 3)
        let words = ["First line of a song\nand the second line", "Another slide\nof the same song"].map { t in b.cue(b.boxes([("Words", t)])) }
        song.edit("Sample") { $0 = b.presentation("Sample", sections: [("Verse 1", [words[0]] + new + [words[1]])]) }; c.documents.saveAll(); print("SAMPLE", song.url.path)
    }
}
