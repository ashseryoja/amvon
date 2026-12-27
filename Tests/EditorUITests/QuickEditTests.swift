import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
import Render
@testable import EditorUI

/// The small window over the slides, far off the screen, driven by clicks and commands.
@Suite(.serialized) @MainActor struct QuickEdits {
    let d: Desk, w: NSWindow, m = EditorUIModule()
    var q: QuickEdit { m.quick }
    /// The slides; panels stand to the left and to the right of them.
    let room = CGRect(x: -5850, y: -5900, width: 700, height: 600)
    init() throws {
        _ = NSApplication.shared
        d = try Desk(slides: 3); m.activate(d.context)
        w = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: 1200, height: 800), styleMask: [.borderless], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.orderBack(nil)
    }
    private func open(_ slide: Int = 1) { d.context.quickEdit?(d.doc.content.cues[slide].id, d.doc, CGRect(x: -5800, y: -5600, width: 250, height: 140), room, w) }
    private func settle(_ ms: Int = 120) async { try? await Task.sleep(for: .milliseconds(ms)) }
    /// A click at a place of the slide, in slide units. Real presses are left out: the text view follows the real pointer then.
    private func press(_ x: Double, _ y: Double) throws { let v = try #require(q.view); v.click(v.toView(CGPoint(x: x, y: y))) }
    private func words(_ slide: Int, _ box: Int) -> String { RichText.plain(d.slide(slide).elements[box]) }

    @Test func everyBoxOfTheSlideIsTypedIn() async throws {
        let before = d.doc.content; open(); let v = try #require(q.view), p = try #require(q.panel); defer { q.close() }
        #expect(p.parent === w && p.title == "Quick edit"); #expect(p.frame.minX >= room.minX && p.frame.maxX <= room.maxX && w.frame.contains(p.frame)); #expect(v.window === p && v.bounds.width >= 480)
        // The first box is ready for typing at once, the caret after the last letter.
        let t = try #require(v.editor.typing); #expect(t.id == d.slide(1).elements[0].id); #expect(p.firstResponder === t.view && !v.mouseDownCanMoveWindow && !t.view.mouseDownCanMoveWindow); #expect(t.view.selectedRange().location == t.view.string.utf16.count)
        t.view.insertText("!", replacementRange: t.view.selectedRange())
        // One click on the words of the other box is enough. What was typed in the first one is in the presentation by then.
        try press(960, 760); let u = try #require(v.editor.typing); #expect(u.id == d.slide(1).elements[1].id && u !== t); #expect(p.firstResponder === u.view); #expect(words(1, 0) == "Rivers run slowly\nto the open sea!")
        u.view.insertText("?", replacementRange: NSRange(location: u.view.string.utf16.count, length: 0)); q.close()
        #expect(words(1, 1) == "second line 2?"); #expect(q.panel == nil && w.childWindows?.isEmpty != false)
        // Nothing but these words changed, and nothing went to a screen.
        var back = d.doc.content; #expect(d.context.live.slide == nil && d.context.live.announcement == nil)
        for i in back.cues.indices { #expect(back.cues[i].raw.string(88) == "future cue"); #expect(back.cues[i].slide?.raw.string(77) == "future slide"); #expect(back.cues[i].slide!.elements.allSatisfy { $0.raw.string(66) == "future element" }) }
        let i = back.cues.firstIndex { $0.id == before.cues[1].id }!; back.cues[i] = before.cues[1]; #expect(back == before)
        // Each box is undone on its own.
        d.doc.undo.undo(); #expect(words(1, 1) == "second line 2" && words(1, 0).hasSuffix("!")); d.doc.undo.undo(); #expect(d.doc.content == before)
    }
    @Test func aClickPutsTheCaretWhereItIs() async throws {
        open(0); let v = try #require(q.view); defer { q.close() }
        let lines = TextLayout(d.slide(0).elements[0]).lines(); try press(lines[0].minX + 2, lines[0].midY); let t = try #require(v.editor.typing); #expect(t.view.selectedRange() == NSRange(location: 0, length: 0))
        try press(lines[1].maxX - 2, lines[1].midY); #expect(v.editor.typing === t && t.view.selectedRange() == NSRange(location: t.view.string.utf16.count, length: 0))
        try press(lines[1].minX + 2, lines[1].midY); #expect(t.view.selectedRange().location == ("Morning light\n" as NSString).length)
        // Beside every box typing ends and the window stays.
        try press(30, 30); #expect(v.editor.typing == nil && q.panel != nil && q.panel?.firstResponder === v)
    }
    @Test func keysGoAroundTheBoxesAndOut() async throws {
        open(); let v = try #require(q.view), a = d.slide(1).elements.map(\.id)
        func command(_ s: Selector) { v.editor.typing!.view.doCommand(by: s) }
        command(#selector(NSResponder.insertTab(_:))); #expect(v.editor.typing?.id == a[1]); command(#selector(NSResponder.insertTab(_:))); #expect(v.editor.typing?.id == a[0]); command(#selector(NSResponder.insertBacktab(_:))); #expect(v.editor.typing?.id == a[1])
        v.editor.typing!.view.insertText("New ", replacementRange: NSRange(location: 0, length: 0)); command(#selector(NSResponder.cancelOperation(_:))); #expect(q.panel == nil); #expect(words(1, 1) == "New second line 2"); #expect(!words(1, 0).contains("\t"))
        open(); q.panel?.performClose(nil); #expect(q.panel == nil)
    }
    @Test func theWindowStaysOnItsSlideWhileTheShowGoesOn() async throws {
        open(); let v = try #require(q.view), p = q.panel, cue = d.doc.content.cues[1].id; defer { q.close() }
        d.context.commands.show(cue: d.doc.content.cues[0].id, in: d.doc); d.context.documents.selectedCues = [d.doc.content.cues[2].id]; await settle()
        #expect(q.panel === p && v.editor.slideID == cue && v.editor.typing != nil)
        // Asked for the same slide it only comes to the front; for another one it moves there with the words kept.
        open(); #expect(q.panel === p); v.editor.typing!.view.insertText("Oh ", replacementRange: NSRange(location: 0, length: 0)); open(2); #expect(q.panel !== p && q.view?.editor.slideID == d.doc.content.cues[2].id); #expect(words(1, 0).hasPrefix("Oh Rivers")); #expect(w.childWindows?.count == 1)
    }
    @Test func anotherSongAnotherModeOrADeletedSlideCloseIt() async throws {
        func typed() throws { let t = try #require(q.view?.editor.typing).view; t.insertText("x", replacementRange: NSRange(location: 0, length: 0)) }
        open(); try typed(); d.context.ui.mode = "edit"; await settle(); #expect(q.panel == nil); #expect(words(1, 0).hasPrefix("xRivers")); d.context.ui.mode = "show"; await settle()
        open(); try typed(); let other = try d.context.documents.create(named: "Other", in: d.context.workspace.libraries[0]); d.context.documents.current = other; await settle(); #expect(q.panel == nil); #expect(words(1, 0).hasPrefix("xxRivers"))
        #expect(other.content.cues.allSatisfy { $0.slide?.wordBoxes.isEmpty != false }); d.context.documents.current = d.doc; await settle()
        open(2); let gone = d.doc.content.cues[2].id; d.doc.edit("Delete slide") { p in p.cues.removeAll { $0.id == gone }; for g in p.groups.indices { p.groups[g].cueIDs.removeAll { $0 == gone } } }; await settle(); #expect(q.panel == nil); #expect(d.doc.content.cues.count == 2)
    }
    @Test func undoReachesWhatWasTypedBefore() async throws {
        open(); let v = try #require(q.view), p = try #require(q.panel), a = words(1, 0); defer { q.close() }
        v.editor.typing!.view.insertText("Now ", replacementRange: NSRange(location: 0, length: 0)); v.move(1); #expect(words(1, 0) == "Now " + a)
        let u = try #require(p.delegate?.windowWillReturnUndoManager?(p)); #expect(u === d.doc.undo); u.undo(); await settle(); #expect(words(1, 0) == a); #expect(RichText.plain(v.editor.slide.elements[0]) == a && q.panel != nil)
    }
    /// Boxes that lie over each other: the words decide, not the box on top.
    @Test func wordsUnderThePointerWinOverTheBoxAbove() async throws {
        d.doc.edit("Overlap") { p in p.cues[0].slide!.elements = [box("Low", "low words", ProRect(0, 0, 1920, 1080), size: 80), box("Clock", "12:00", ProRect(0, 900, 400, 100)), box("High", "high words", ProRect(0, 100, 1920, 300), size: 80)] }
        d.doc.edit("Lock") { p in p.cues[0].slide!.edit(p.cues[0].slide!.elements[1].id) { $0.isLocked = true } }
        open(0); let v = try #require(q.view), e = d.slide(0).elements; defer { q.close() }
        #expect(d.slide(0).wordBoxes.map(\.name) == ["Low", "High"])
        #expect(v.hit(v.toView(CGPoint(x: 960, y: 250)))?.id == e[2].id); #expect(v.hit(v.toView(CGPoint(x: 960, y: 540)))?.id == e[0].id); #expect(v.hit(v.toView(CGPoint(x: 100, y: 120)))?.id == e[2].id); #expect(v.hit(v.toView(CGPoint(x: 100, y: 950)))?.id == e[0].id)
    }
    @Test func theWindowStaysInsideTheProgram() {
        let room = CGRect(x: 0, y: 0, width: 1400, height: 850), wide = ProSize(1920, 1080)
        let a = QuickEdit.layout(over: CGRect(x: 300, y: 500, width: 400, height: 225), slide: wide, room: room); #expect(a.slide == CGSize(width: 560, height: 315))
        // The slide in the window begins where the slide under it begins.
        #expect(a.frame.minX + QuickEdit.edge == 300 && a.frame.maxY - QuickEdit.head == 725)
        for p in [CGRect(x: 1300, y: 10, width: 250, height: 140), CGRect(x: -50, y: 800, width: 250, height: 140)] { #expect(room.contains(QuickEdit.layout(over: p, slide: wide, room: room).frame)) }
        let tall = QuickEdit.layout(over: CGRect(x: 0, y: 0, width: 300, height: 500), slide: ProSize(1080, 1920), room: room); #expect(room.contains(tall.frame)); #expect(abs(tall.slide.height / tall.slide.width - 1920 / 1080) < 0.01)
    }
    @Test func pictures() async throws {
        guard ProcessInfo.processInfo.environment["AMVON_PICTURES"] != nil else { return }
        open(); let v = try #require(q.view), size = v.bounds.size, full = q.panel!.frame.size; v.move(1); v.editor.typing!.view.setSelectedRange(NSRange(location: 0, length: 6))
        await photograph("quick-edit", full, QuickEditFace(title: "Slide 2 · Verse 1", view: v, size: size) {}); q.close()
    }
}
