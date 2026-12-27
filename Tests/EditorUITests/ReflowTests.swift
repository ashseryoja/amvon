import AppKit
import Testing
import Core
import ProFormat
import Render
@testable import EditorUI

@Suite(.serialized) @MainActor struct Reflow {
    private func text(_ d: Desk, _ cue: Int, _ box: Int = 0) -> String { RichText.plain(d.slide(cue).elements[box]) }
    private func order(_ d: Desk) -> [String] { d.doc.content.sequence(arrangement: "").map { RichText.plain($0.cue.slide!.elements[0]) } }

    @Test func splitsBothLanguagesAndKeepsStyles() throws {
        let d = try Desk(slides: 3), m = ReflowModel(d.context, d.doc)
        d.doc.edit("t") { p in var s = p.cues[0].slide!; s.edit(s.elements[1].id) { ReflowTools.type("first half\nsecond half", in: &$0) }
            s.edit(s.elements[0].id) { SlideEditor.restyle(&$0) { TextStyle.setSize(110, &$0) } }; s.notesRTF = NSAttributedString(string: "note").rtfData; p.cues[0].slide = s; p.cues[0].hotKey = 7 }
        d.doc.undo.removeAllActions(); let start = d.doc.content, r = m.rows[0]
        m.split(at: .init(row: r.id, box: r.boxes[0].id, at: 14))
        #expect(d.doc.content.cues.count == 4); #expect(order(d) == ["Morning light", "over the hills", "Rivers run slowly\nto the open sea", "Stars above us\nshine all night"])
        #expect(text(d, 0, 1) == "first half" && text(d, 1, 1) == "second half"); #expect(d.doc.content.groups.map(\.cueIDs.count) == [3, 1])
        let a = d.slide(0), b = d.slide(1); #expect(TextStyle.font(RichText.styled(b.elements[0]).attributes(at: 0, effectiveRange: nil)).pointSize == 110)
        #expect(b.elements[0].raw.string(66) == "future element" && b.raw.string(77) == "future slide"); #expect(Set(a.elements.map(\.id)).isDisjoint(with: b.elements.map(\.id)) && a.id != b.id)
        #expect(b.notesRTF == nil && a.notesRTF != nil); #expect(d.doc.content.cues[1].hotKey == nil && d.doc.content.cues[0].hotKey == 7); #expect(m.goes?.at == 0)
        d.doc.undo.undo(); #expect(d.doc.content == start); #expect(!d.doc.undo.canUndo)
        // Words typed just before a split are a step of their own.
        m.type(r.id, r.boxes[0].id, "Morning lights\nover the hills"); m.split(at: .init(row: r.id, box: r.boxes[0].id, at: 15)); #expect(text(d, 0) == "Morning lights")
        RunLoop.main.run(until: Date() + 0.02); d.doc.undo.undo(); #expect(text(d, 0) == "Morning lights\nover the hills"); d.doc.undo.undo(); #expect(d.doc.content == start); #expect(!d.doc.undo.canUndo)
    }
    @Test func splitWithinALineDropsTheSpace() throws {
        let d = try Desk(), id = d.doc.content.cues[0].id; d.doc.edit("s") { ReflowTools.split(&$0, cue: id, element: $0.cues[0].slide!.elements[0].id, at: 7) }
        #expect(text(d, 0) == "Morning" && text(d, 1) == "light\nover the hills"); #expect(text(d, 0, 1) == "second line 1" && text(d, 1, 1) == "")
        // The empty box still knows its look.
        #expect(TextStyle.font(RichText.baseAttributes(d.slide(1).elements[1])).pointSize == 48)
    }
    @Test func joinsAndGivesBackTheSame() throws {
        let d = try Desk(slides: 3), m = ReflowModel(d.context, d.doc), first = d.doc.content.cues[0].id
        m.join(d.doc.content.cues[1].id)
        #expect(d.doc.content.cues.count == 2); #expect(text(d, 0) == "Morning light\nover the hills\nRivers run slowly\nto the open sea"); #expect(text(d, 0, 1) == "second line 1\nsecond line 2")
        #expect(d.doc.content.groups[0].cueIDs == [first]); #expect(m.goes == .init(row: first, box: d.slide(0).elements[0].id, at: 29)); #expect(d.slide().elements.count == 2)
        // A slide never joins across a group.
        m.join(d.doc.content.cues[1].id); #expect(d.doc.content.cues.count == 2)
        d.doc.undo.undo(); #expect(d.doc.content.cues.count == 3); #expect(!d.doc.undo.canUndo)
    }
    @Test func typingKeepsStylesAndSavesOnce() throws {
        let d = try Desk(), e = d.editor(); e.selection = [e.elements[0].id]
        d.doc.edit("t") { p in var s = p.cues[0].slide!; s.edit(s.elements[0].id) { x in let t = NSMutableAttributedString(attributedString: RichText.styled(x)); t.addAttribute(.foregroundColor, value: ProColor(1, 0, 0).ns, range: NSRange(location: 0, length: 7)); RichText.store(t, in: &x) }; p.cues[0].slide = s }
        d.doc.undo.removeAllActions(); let m = ReflowModel(d.context, d.doc), r = m.rows[0]
        m.type(r.id, r.boxes[0].id, "Mornings light\nover the hills"); m.type(r.id, r.boxes[0].id, "Mornings light\nover the green hills"); #expect(!d.doc.undo.canUndo)
        #expect(m.rows[0].boxes[0].text.contains("green")); m.flush()
        let t = RichText.styled(d.slide().elements[0]); #expect(t.string == "Mornings light\nover the green hills"); #expect(ProColor(t.attribute(.foregroundColor, at: 7, effectiveRange: nil) as! NSColor).looks(like: ProColor(1, 0, 0))); #expect(ProColor(t.attribute(.foregroundColor, at: 9, effectiveRange: nil) as! NSColor).looks(like: .white))
        d.doc.undo.undo(); #expect(text(d, 0) == "Morning light\nover the hills"); #expect(!d.doc.undo.canUndo)
    }
    @Test func pastedVersesBecomeSlides() throws {
        let d = try Desk(), m = ReflowModel(d.context, d.doc), r = m.rows[1], n = r.boxes[0].text.utf16.count
        #expect(m.paste("one\ntwo\r\n\r\nthree\n  \n\nfour\n", r.id, r.boxes[0].id, NSRange(location: 0, length: n)))
        #expect(order(d) == ["Morning light\nover the hills", "one\ntwo", "three", "four"]); #expect(!m.paste("just one line", r.id, r.boxes[0].id, NSRange(location: 0, length: 0)))
        d.doc.undo.undo(); #expect(order(d).count == 2); #expect(!d.doc.undo.canUndo)
    }
    @Test func keysLeadThroughTheSong() throws {
        let d = try Desk(), m = ReflowModel(d.context, d.doc), a = m.rows[0], b = m.rows[1]
        #expect(m.leave(.down, a.id, a.boxes[0].id, NSRange())); #expect(m.goes == .init(row: a.id, box: a.boxes[1].id, at: 0))
        #expect(m.leave(.down, a.id, a.boxes[1].id, NSRange())); #expect(m.goes == .init(row: b.id, box: b.boxes[0].id, at: 0))
        #expect(m.leave(.up, b.id, b.boxes[0].id, NSRange())); #expect(m.goes == .init(row: a.id, box: a.boxes[1].id, at: 13)); #expect(!m.leave(.up, a.id, a.boxes[0].id, NSRange()))
    }
    @Test func groupsDivideAndJoin() throws {
        let d = try Desk(slides: 3), groups = d.doc.content.groups.map(\.id)
        d.doc.edit("a") { $0.arrangements = [ProArrangement(name: "Short", groupIDs: [groups[0], groups[1], groups[0]])] }
        let cue = d.doc.content.cues[1].id; d.doc.edit("g") { ReflowTools.startGroup(&$0, at: cue, name: "Bridge", color: .white) }
        let g = d.doc.content.groups; #expect(g.map(\.name) == ["Verse 1", "Bridge", "Chorus"]); #expect(g[1].cueIDs == [cue]); #expect(d.doc.content.arrangements[0].groupIDs == [groups[0], g[1].id, groups[1], groups[0], g[1].id])
        d.doc.edit("j") { ReflowTools.joinGroup(&$0, g[1].id) }; #expect(d.doc.content.groups.map(\.cueIDs.count) == [2, 1]); #expect(d.doc.content.arrangements[0].groupIDs == [groups[0], groups[1], groups[0]])
    }
    @Test func retypingHandlesEmojiAndEmptyText() {
        let a = NSAttributedString(string: "a😀b"), b = a.retyped(as: "a😁b", empty: [:]); #expect(b.string == "a😁b")
        #expect(NSAttributedString().retyped(as: "new", empty: [.kern: 2]).attribute(.kern, at: 0, effectiveRange: nil) as? Int == 2); #expect(a.retyped(as: "", empty: [:]).length == 0)
    }
}
