import AppKit
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

/// Slides that come from elsewhere, such as verses copied on the Bible page.
@Suite(.serialized) @MainActor struct Pasting {
    let c = temporaryContext(), model: ShowModel, d: PresentationDocument, board = NSPasteboard(name: .init("amvon-test-\(UUID())"))
    init() throws { model = ShowModel(c); d = try open(song("S", [("Verse", ["a", "b"]), ("Chorus", ["c"])]), in: c) }
    private func verses(_ n: Int) -> SlideClip { SlideClip(song("x", [("x", (1...n).map { "verse \($0)" })]).cues.map { var c = $0; c.isScripture = true; c.label = ProLabel("John 3:\(n)"); return c }, name: "John 3")! }
    private func key(_ code: UInt16, _ m: NSEvent.ModifierFlags, _ w: NSWindow) -> NSEvent { NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: m, timestamp: 0, windowNumber: w.windowNumber, context: nil, characters: "մ", charactersIgnoringModifiers: "մ", isARepeat: false, keyCode: code)! }

    @Test func versesStandBehindTheChosenSlide() throws {
        verses(2).write(to: board, words: "words"); #expect(board.string(forType: .string) == "words"); let e = model.entries[0]; model.select(e.id)
        model.paste(from: board); model.rebuild(); #expect(d.content.outline == "Verse:a,verse 1,verse 2,b Chorus:c"); #expect(model.selection.count == 2 && d.undo.undoActionName == "Paste slides")
        // They are fitted into the look of verses, the words of the song are not.
        #expect(model.entries.map(\.info.fits) == [false, true, true, false, false]); #expect(try d.content.reread().cues.filter(\.isScripture).count == 2)
        model.show(model.entries[0]); #expect(c.live.slide?.fits == false && c.live.slide?.nextFits == true); model.step(1); #expect(c.live.slide?.fits == true && c.live.slide?.nextFits == true); model.step(1); #expect(c.live.slide?.nextFits == false)
        // Copied again they stay verses. Copying the slides of a Bible file makes them verses anywhere.
        model.select(model.entries[1].id); model.copy(model.targets(), to: board); #expect(SlideClip.read(board)?.cues.map(\.isScripture) == [true])
        var p = song("P", [("Psalm", ["x"])]); #expect(SlideClip([p.id("x")], from: p)?.cues[0].isScripture == false); p.raw.set(15, message: WireMessage()); #expect(SlideClip([p.id("x")], from: p)?.cues[0].isScripture == true)
        d.undo.undo(); #expect(d.content.outline == "Verse:a,b Chorus:c")
    }
    @Test func theLookOfVersesInTheGrid() throws {
        verses(1).write(to: board); model.pasteAtEnd(from: board); model.rebuild(); #expect(d.content.outline == "Verse:a,b Chorus:c,verse 1")
        var look = d.content.cues[0].slide!; look.elements[0].name = Theming.verse; let words = model.entries[0].info, verse = model.entries[3].info
        model.options.usesTheme = false; c.live.scriptureLook = look; model.refreshTheme(); #expect(model.verses == nil && model.theme(for: verse) == nil, "slides as they are in the file")
        model.options.usesTheme = true; model.refreshTheme(); #expect(model.theme(for: verse)?.isScripture == true && model.theme(for: verse)?.slide == look); #expect(model.theme(for: words) == model.theme && model.theme?.isScripture != true)
        c.live.scriptureLook = nil; model.refreshTheme(); #expect(model.theme(for: verse) == model.theme)
    }
    @Test func intoAnEmptyPresentation() { var p = ProPresentation(name: "E", size: ProSize(1920, 1080)); p.cues = []; p.groups = []; p.paste(verses(2), after: nil); #expect(p.outline == "John 3:verse 1,verse 2") }
    /// Control-V works as Command-V does, with any layout, and both also right after another page had the keys.
    @Test func keysAfterAnotherPage() async throws {
        final class Page: ObservableObject { @Published var isBible = true }
        struct Both: View { @ObservedObject var page: Page; let model: ShowModel, c: AppContext; @State var text = ""
            var body: some View { if page.isBible { TextField("Book", text: $text) } else { ShowView(model: model, advance: AutoAdvance(c)) } } }
        verses(1).write(to: board); c.ui.mode = "show"; let page = Page(), keys = ShowKeys(model)
        let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 900, height: 500), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.contentView = NSHostingView(rootView: Both(page: page, model: model, c: c).frame(width: 900, height: 500)); w.layoutIfNeeded()
        func field(_ v: NSView) -> NSTextField? { (v as? NSTextField).flatMap { $0.placeholderString == "Book" ? $0 : nil } ?? v.subviews.lazy.compactMap(field).first }
        for turn in 1...2 {
            page.isBible = true; for _ in 0..<100 where field(w.contentView!) == nil { try await Task.sleep(for: .milliseconds(10)); w.layoutIfNeeded() }
            w.makeFirstResponder(try #require(field(w.contentView!))); #expect(w.firstResponder is NSText); #expect(!keys.take(key(9, .control, w), board: board), "in a field the keys belong to the text")
            page.isBible = false; for _ in 0..<100 where w.firstResponder is NSText || model.window !== w { try await Task.sleep(for: .milliseconds(10)); w.layoutIfNeeded() }
            let n = d.content.cues.count; print("KEYS AFTER THE BIBLE PAGE", turn, type(of: w.firstResponder!))
            if w.firstResponder is SlideResponder { model.paste(from: board) } else { #expect(keys.take(key(9, .command, w), board: board)) }
            #expect(d.content.cues.count == n + 1); model.rebuild(); #expect(keys.take(key(9, .control, w), board: board)); #expect(d.content.cues.count == n + 2); model.rebuild()
        }
        #expect(keys.take(key(8, .control, w), board: board) && !keys.take(key(9, [.control, .shift], w), board: board)); w.contentView = nil; board.releaseGlobally()
    }
}
