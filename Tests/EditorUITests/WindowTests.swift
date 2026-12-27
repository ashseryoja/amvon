import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
import Render
@testable import EditorUI

/// Views in a real, invisible window, driven the way a keyboard does it.
@Suite(.serialized) @MainActor struct Windows {
    private func window<V: View>(_ v: V, _ size: CGSize = CGSize(width: 1100, height: 760)) async -> NSWindow {
        let w = NSWindow(contentRect: CGRect(origin: .zero, size: size), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false
        w.contentView = NSHostingView(rootView: v.frame(width: size.width, height: size.height)); w.layoutIfNeeded(); await settle(); return w
    }
    private func settle() async { try? await Task.sleep(for: .milliseconds(120)) }
    /// The keyboard moves on after the next layout pass, which takes longer on a busy Mac.
    private func focus(_ w: NSWindow, on i: Int) async -> Bool { for _ in 0..<100 { let a = areas(w); if a.indices.contains(i), w.firstResponder === a[i] { return true }; try? await Task.sleep(for: .milliseconds(20)) }; return false }
    private func all<T: NSView>(_ v: NSView?, _ t: T.Type) -> [T] { guard let v else { return [] }; return (v as? T).map { [$0] } ?? v.subviews.flatMap { all($0, t) } }
    private func areas(_ w: NSWindow) -> [PlainEditor.Area] { all(w.contentView, PlainEditor.Area.self).sorted { $0.convert(CGPoint.zero, to: nil).y > $1.convert(CGPoint.zero, to: nil).y } }

    @Test func reflowByKeyboard() async throws {
        let d = try Desk(slides: 3), m = ReflowModel(d.context, d.doc), w = await window(ReflowView(m)); defer { w.contentView = nil }
        var a = areas(w); #expect(a.map(\.string) == ["Morning light\nover the hills", "second line 1", "Rivers run slowly\nto the open sea", "second line 2", "Stars above us\nshine all night", "second line 3"])
        #expect(w.makeFirstResponder(a[0])); a[0].setSelectedRange(NSRange(location: 13, length: 0)); a[0].insertText("s", replacementRange: a[0].selectedRange()); #expect(!d.doc.undo.canUndo)
        // Option-Return divides, and the cursor lands in the new slide.
        a[0].doCommand(by: #selector(NSResponder.insertNewlineIgnoringFieldEditor(_:))); await settle()
        #expect(d.doc.content.cues.count == 4); a = areas(w); #expect(a.count == 8); #expect(a[0].string == "Morning lights" && a[2].string == "over the hills"); #expect(w.firstResponder === a[2]); #expect(a[2].selectedRange().location == 0)
        // Backspace at the start joins again.
        a[2].doCommand(by: #selector(NSResponder.deleteBackward(_:))); await settle(); a = areas(w)
        #expect(d.doc.content.cues.count == 3); #expect(a[0].string == "Morning lights\nover the hills"); #expect(w.firstResponder === a[0]); #expect(a[0].selectedRange().location == 15)
        // Arrows walk from box to box.
        a[0].setSelectedRange(NSRange(location: 20, length: 0)); a[0].doCommand(by: #selector(NSResponder.moveDown(_:))); await settle(); #expect(await focus(w, on: 1))
        a = areas(w); a[1].doCommand(by: #selector(NSResponder.insertBacktab(_:))); await settle(); #expect(await focus(w, on: 0))
        // Undo first keeps what is being typed as its own step.
        a = areas(w); a[0].setSelectedRange(NSRange(location: 0, length: 0)); a[0].insertText("X", replacementRange: a[0].selectedRange()); #expect(a[0].undoManager?.canUndo == false); #expect(RichText.plain(d.slide().elements[0]).hasPrefix("X")); d.doc.undo.undo(); await settle(); #expect(areas(w)[0].string == "Morning lights\nover the hills")
    }
    @Test func notesAreSavedWhenLeft() async throws {
        let d = try Desk(), e = d.editor(), w = await window(ScrollView { SlideInspector(editor: e) }, CGSize(width: 292, height: 1200)); defer { w.contentView = nil }
        let a = areas(w); #expect(a.count == 1); w.makeFirstResponder(a[0]); a[0].insertText("Slowly here", replacementRange: NSRange(location: 0, length: 0)); #expect(d.slide().notesRTF == nil)
        w.makeFirstResponder(nil); #expect(RichText.parse(d.slide().notesRTF).string == "Slowly here"); await settle(); #expect(a[0].string == "Slowly here")
    }
    @Test func editModeFollowsTheChosenSlide() async throws {
        let d = try Desk(slides: 3); d.context.documents.selectedCues = [d.doc.content.cues[2].id]; var seen: [Bool] = []; let old = EditorFocus.shared.changed; EditorFocus.shared.changed = { seen.append($0 != nil) }; defer { EditorFocus.shared.changed = old }
        let w = await window(EditMode(d.context)); let c = all(w.contentView, CanvasView.self); #expect(c.count == 1); let e = c[0].editor
        #expect(e.slideID == d.doc.content.cues[2].id); #expect(w.firstResponder === c[0]); #expect(seen == [true]); #expect(EditorFocus.shared.editor === e)
        // Typing in place: text goes in, Escape ends it.
        e.selection = [e.elements[0].id]; e.beginTyping(e.elements[0].id, selectAll: true); await settle(); let t = e.typing!.view; #expect(t.window === w); #expect(w.firstResponder === t)
        t.insertText("Fresh words", replacementRange: t.selectedRange()); e.endTyping(); await settle(); #expect(RichText.plain(d.slide(2).elements[0]) == "Fresh words"); #expect(d.doc.undo.canUndo)
        // Another presentation, then none.
        let other = try d.context.documents.create(named: "Other", in: d.context.workspace.libraries[0]); d.context.documents.current = other; await settle(); #expect(all(w.contentView, CanvasView.self).first?.editor.host.document === other)
        d.context.documents.current = nil; await settle(); #expect(all(w.contentView, CanvasView.self).isEmpty); w.contentView = nil; await settle(); #expect(seen.last == false)
    }
    @Test func windowsHaveTheirOwnUndo() async throws {
        let d = try Desk(); #expect(ThemeStore(d.context.workspace).create("Evening") != nil); let w = await window(ThemeWindow(d.context)); defer { w.contentView = nil }
        let e = all(w.contentView, CanvasView.self)[0].editor; e.insertShape(.ellipse, name: "Circle"); e.commit()
        let u = w.delegate?.windowWillReturnUndoManager?(w); #expect(u?.canUndo == true); #expect(!d.doc.undo.canUndo); u?.undo(); e.reload(); #expect(e.elements.count == 1)
        var saved: ProSlide?; let h = SingleHost("Prop", d.slide()) { saved = $0 }, p = SlideEditor(d.context, h), w2 = await window(SlideWindow(title: "Prop", editor: p, host: h)); defer { w2.contentView = nil }
        p.insertText(); p.endTyping(); p.commit(); #expect(saved?.elements.count == 3); #expect(w2.delegate?.windowWillReturnUndoManager?(w2) === h.undo)
    }
}
