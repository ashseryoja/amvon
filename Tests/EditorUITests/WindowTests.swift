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
    private func all<T: NSView>(_ v: NSView?, _ t: T.Type) -> [T] { guard let v else { return [] }; return (v as? T).map { [$0] } ?? v.subviews.flatMap { all($0, t) } }
    private func areas(_ w: NSWindow) -> [PlainEditor.Area] { all(w.contentView, PlainEditor.Area.self).sorted { $0.convert(CGPoint.zero, to: nil).y > $1.convert(CGPoint.zero, to: nil).y } }

    @Test func notesAreSavedWhenLeft() async throws {
        let d = try Desk(), e = d.editor(), w = await window(ScrollView { SlideInspector(editor: e) }, CGSize(width: 292, height: 1200)); defer { w.contentView = nil }
        let a = areas(w); #expect(a.count == 1); w.makeFirstResponder(a[0]); a[0].insertText("Slowly here", replacementRange: NSRange(location: 0, length: 0)); #expect(d.slide().notesRTF == nil)
        w.makeFirstResponder(nil); #expect(RichText.parse(d.slide().notesRTF).string == "Slowly here"); await settle(); #expect(a[0].string == "Slowly here")
    }
    /// A click on another slide or object while the words are still being typed: they belong to where they were typed.
    @Test func whatIsTypedStaysWithItsSlideAndObject() async throws {
        let d = try Desk(), e = d.editor(), w = await window(ScrollView { SlideInspector(editor: e) }, CGSize(width: 292, height: 1200)); defer { w.contentView = nil }
        let a = areas(w)[0]; w.makeFirstResponder(a); a.insertText("Slowly here", replacementRange: NSRange(location: 0, length: 0)); e.show(d.doc.content.cues[1].id); await settle(); w.makeFirstResponder(nil); await settle()
        #expect(RichText.parse(d.slide(0).notesRTF).string == "Slowly here"); #expect(d.slide(1).notesRTF == nil); #expect(a.string.isEmpty)
        // The same for the name of an object, also when the next one has the same name.
        e.selection = [e.elements[0].id]; e.applySelected("n") { $0.name = "Same" }; e.selection = [e.elements[1].id]; e.applySelected("n") { $0.name = "Same" }; e.selection = [e.elements[0].id]
        let w2 = await window(InspectorColumn(editor: e, tab: .shape), CGSize(width: 292, height: 900)); defer { w2.contentView = nil }
        let f = try #require(all(w2.contentView, NSTextField.self).first { $0.stringValue == "Same" }); w2.makeFirstResponder(f); (w2.firstResponder as? NSTextView)?.insertText("New", replacementRange: NSRange(location: 0, length: 4)); await settle()
        e.selection = [e.elements[1].id]; await settle(); w2.makeFirstResponder(nil); await settle(); #expect(e.elements.map(\.name) == ["New", "Same"])
    }
    /// The inspector opens on what was looked at last for an object.
    @Test func theInspectorRemembersTextOrShape() async throws {
        let old = UserDefaults.standard.string(forKey: "editor.objectTab"); defer { UserDefaults.standard.set(old, forKey: "editor.objectTab") }
        let d = try Desk(), e = d.editor(); func fields(_ w: NSWindow) -> Int { all(w.contentView, NSTextField.self).filter { $0.stringValue == "Main" }.count }
        for (tab, name) in [("text", 0), ("shape", 1)] {
            UserDefaults.standard.set(tab, forKey: "editor.objectTab"); e.selection = []; let w = await window(InspectorColumn(editor: e), CGSize(width: 292, height: 900))
            e.selection = [e.elements[0].id]; await settle(); #expect(fields(w) == name, "\(tab)"); w.contentView = nil
        }
    }
    @Test func retypingHandlesEmojiAndEmptyText() {
        let a = NSAttributedString(string: "a😀b"), b = a.retyped(as: "a😁b", empty: [:]); #expect(b.string == "a😁b")
        #expect(NSAttributedString().retyped(as: "new", empty: [.kern: 2]).attribute(.kern, at: 0, effectiveRange: nil) as? Int == 2); #expect(a.retyped(as: "", empty: [:]).length == 0)
    }
    @Test func moduleRegistersEverything() throws {
        let d = try Desk(), m = EditorUIModule(); m.activate(d.context); let ui = d.context.ui
        #expect(ui.entries(.mode).map(\.id) == ["edit"]); #expect(ui.entries(.window).map(\.id) == ["themes"]); #expect(ui.entries(.toolbar).map(\.id) == ["quickStyle"]); #expect(d.context.editSlide != nil)
        // Keys do not clash with each other.
        let keys = EditorCommand.menu.filter { !$0.key.isEmpty }.map { "\($0.mods.rawValue) \($0.key)" }; #expect(Set(keys).count == keys.count)
    }
    @Test func editModeFollowsTheChosenSlide() async throws {
        let d = try Desk(slides: 3); d.context.documents.selectedCues = [d.doc.content.cues[2].id]; var seen: [Bool] = []; let old = EditorFocus.shared.changed; EditorFocus.shared.changed = { seen.append($0 != nil) }; defer { EditorFocus.shared.changed = old }
        let w = await window(EditMode(d.context)); let c = all(w.contentView, CanvasView.self); #expect(c.count == 1); let e = c[0].editor
        #expect(e.slideID == d.doc.content.cues[2].id); #expect(w.firstResponder === c[0]); #expect(seen.first == true); #expect(EditorFocus.shared.editor === e)
        // Typing in place: text goes in, Escape ends it.
        e.selection = [e.elements[0].id]; e.beginTyping(e.elements[0].id, selectAll: true); await settle(); let t = e.typing!.view; for _ in 0..<100 where w.firstResponder !== t { try await Task.sleep(for: .milliseconds(20)) }; #expect(t.window === w); #expect(w.firstResponder === t)
        t.insertText("Fresh words", replacementRange: t.selectedRange()); e.endTyping(); await settle(); #expect(RichText.plain(d.slide(2).elements[0]) == "Fresh words"); #expect(d.doc.undo.canUndo)
        // Another presentation, then none.
        let other = try d.context.documents.create(named: "Other", in: d.context.workspace.libraries[0]); d.context.documents.current = other; await settle(); #expect(all(w.contentView, CanvasView.self).first?.editor.host.document === other)
        d.context.documents.current = nil; await settle(); #expect(all(w.contentView, CanvasView.self).isEmpty); w.contentView = nil; for _ in 0..<100 where seen.last != false { try await Task.sleep(for: .milliseconds(20)) }; #expect(seen.last == false)
    }
    @Test func windowsHaveTheirOwnUndo() async throws {
        let d = try Desk(); #expect(ThemeStore(d.context.workspace).create("Evening") != nil); let w = await window(ThemeWindow(d.context)); defer { w.contentView = nil }
        let e = all(w.contentView, CanvasView.self)[0].editor; e.insertShape(.ellipse, name: "Circle"); e.commit()
        let u = w.delegate?.windowWillReturnUndoManager?(w); #expect(u?.canUndo == true); #expect(!d.doc.undo.canUndo); u?.undo(); e.reload(); #expect(e.elements.count == 1)
        var saved: ProSlide?; let h = SingleHost("Prop", d.slide()) { saved = $0 }, p = SlideEditor(d.context, h), w2 = await window(SlideWindow(title: "Prop", editor: p, host: h)); defer { w2.contentView = nil }
        p.insertText(); p.endTyping(); p.commit(); #expect(saved?.elements.count == 3); #expect(w2.delegate?.windowWillReturnUndoManager?(w2) === h.undo)
    }
}
