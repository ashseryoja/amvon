import Core
import Foundation
import ProFormat
import Render

/// Dividing and joining slides of a song. Styles, second-language boxes and everything else on a slide stay with its words.
enum ReflowTools {
    static let empty = RichText.attributes(font: "Helvetica Neue", size: 60, color: .white)
    /// Text boxes with words of their own, the largest first: that one is the main text.
    static func boxes(_ s: ProSlide) -> [ProElement] {
        let all = s.elements.filter { $0.isTextBox && $0.textLink == nil }
        func weight(_ e: ProElement) -> Double { let f = e.frame, w = max(0, min(f.x + f.width, s.size.width) - max(f.x, 0)), h = max(0, min(f.y + f.height, s.size.height) - max(f.y, 0)); return w * h }
        return all.enumerated().sorted { a, b in weight(a.element) != weight(b.element) ? weight(a.element) > weight(b.element) : a.offset < b.offset }.map(\.element)
    }
    static func put(_ t: NSAttributedString, in e: inout ProElement) { let look = RichText.baseAttributes(e); RichText.store(t, in: &e, emptyStyle: look) }
    /// Where the lines of a text begin.
    private static func starts(_ s: NSAttributedString) -> [Int] {
        let n = s.string as NSString; var out: [Int] = [], i = 0
        while i < n.length { let r = n.lineRange(for: NSRange(location: i, length: 0)); out.append(i); i = NSMaxRange(r) }
        return out
    }
    private static func cut(_ s: NSAttributedString, at i: Int) -> (NSAttributedString, NSAttributedString) {
        let n = s.string as NSString; var a = min(max(0, i), n.length), b = a
        let blank = CharacterSet.whitespacesAndNewlines
        while a > 0, let u = UnicodeScalar(n.character(at: a - 1)), blank.contains(u) { a -= 1 }
        while b < n.length, let u = UnicodeScalar(n.character(at: b)), blank.contains(u) { b += 1 }
        return (s.attributedSubstring(from: NSRange(location: 0, length: a)), s.attributedSubstring(from: NSRange(location: b, length: n.length - b)))
    }

    /// Divides a slide at a place in one of its texts. Other boxes are divided at the matching line. Returns the new slide's cue.
    @discardableResult static func split(_ p: inout ProPresentation, cue id: String, element: String, at place: Int) -> String? {
        guard let i = p.cues.firstIndex(where: { $0.id == id }), let old = p.cues[i].slide, let main = old.element(element) else { return nil }
        let text = RichText.styled(main), parts = cut(text, at: place), all = starts(text).count, first = starts(parts.0).count
        var a = old, b = old
        a.edit(element) { put(parts.0, in: &$0) }; b.edit(element) { put(parts.1, in: &$0) }
        for e in boxes(old) where e.id != element {
            let t = RichText.styled(e), rows = starts(t); guard !rows.isEmpty else { continue }
            // Same number of lines: line for line. Otherwise in the same proportion, at the end of a line.
            let n = all == 0 ? 0 : min(rows.count, rows.count == all ? first : Int((Double(rows.count) * Double(first) / Double(all)).rounded(.up)))
            let c = cut(t, at: n < rows.count ? rows[n] : t.length)
            a.edit(e.id) { put(c.0, in: &$0) }; b.edit(e.id) { put(c.1, in: &$0) }
        }
        var cue = p.cues[i]; cue.id = newProID(); cue.hotKey = nil
        b = b.withNewIdentity(); b.notesRTF = nil
        // Media, macros and other actions belong to the moment the first slide appears.
        cue.actions = cue.actions.filter { $0.kind == .slide }.prefix(1).map { x in var x = x; x.raw.edit([1]) { $0.set(1, string: newProID()) }; x.label = nil; return x }
        cue.slide = b; p.cues[i].slide = a; p.cues.insert(cue, at: i + 1)
        for g in p.groups.indices { var ids = p.groups[g].cueIDs; guard let at = ids.firstIndex(where: { $0.caseInsensitiveCompare(id) == .orderedSame }) else { continue }; ids.insert(cue.id, at: at + 1); p.groups[g].cueIDs = ids }
        return cue.id
    }

    /// Joins a slide to the one before it. Returns where the second text begins in the first slide's main box.
    @discardableResult static func join(_ p: inout ProPresentation, _ first: String, _ second: String) -> Int? {
        guard let i = p.cues.firstIndex(where: { $0.id == first }), let j = p.cues.firstIndex(where: { $0.id == second }), i != j, var a = p.cues[i].slide, let b = p.cues[j].slide else { return nil }
        var left = boxes(b), place = 0
        for (n, e) in boxes(a).enumerated() {
            let k = left.firstIndex { !e.name.isEmpty && $0.name.caseInsensitiveCompare(e.name) == .orderedSame } ?? (left.isEmpty || !e.name.isEmpty && boxes(b).contains { !$0.name.isEmpty } && n > 0 ? nil : 0)
            let one = RichText.styled(e), m = NSMutableAttributedString(attributedString: one)
            if let k {
                let two = RichText.styled(left.remove(at: k))
                if one.length > 0, two.length > 0 { m.append(NSAttributedString(string: "\n", attributes: one.attributes(at: one.length - 1, effectiveRange: nil))) }
                if n == 0 { place = m.length }
                m.append(two)
            } else if n == 0 { place = m.length }
            if m.length != one.length { a.edit(e.id) { put(m, in: &$0) } }
        }
        // Whatever the first slide has no counterpart for moves over instead of disappearing.
        var extra = left.filter { !RichText.plain($0).isEmpty }
        extra += b.elements.filter { e in (!e.isTextBox || e.textLink != nil) && !a.elements.contains { $0.frame == e.frame && $0.shape == e.shape && $0.isTextBox == e.isTextBox } }
        if !extra.isEmpty { a.elements += extra }
        let notes = [a.notesRTF, b.notesRTF].map(RichText.parse).filter { $0.length > 0 }
        if notes.count == 2 { let m = NSMutableAttributedString(attributedString: notes[0]); m.append(NSAttributedString(string: "\n")); m.append(notes[1]); a.notesRTF = m.rtfData } else if a.notesRTF == nil, let n = b.notesRTF { a.notesRTF = n }
        p.cues[i].slide = a
        let has = Set(p.cues[i].actions.map(\.typeCode)), more = p.cues[j].actions.filter { $0.kind != .slide && !has.contains($0.typeCode) }
        if !more.isEmpty { p.cues[i].actions += more }
        p.cues.remove(at: j)
        for g in p.groups.indices where p.groups[g].cueIDs.contains(second) { p.groups[g].cueIDs.removeAll { $0 == second } }
        return place
    }

    /// Starts a new group at a slide. Arrangements play the new part right after the old one, so nothing is lost there.
    static func startGroup(_ p: inout ProPresentation, at cue: String, name: String, color: ProColor) {
        guard let g = p.groups.firstIndex(where: { $0.cueIDs.contains(cue) }), let at = p.groups[g].cueIDs.firstIndex(of: cue) else { return }
        if at == 0 { p.groups[g].name = name; p.groups[g].color = color; return }
        var n = ProGroup(name: name, color: color); let old = p.groups[g].id
        n.cueIDs = Array(p.groups[g].cueIDs[at...]); p.groups[g].cueIDs = Array(p.groups[g].cueIDs[..<at]); p.groups.insert(n, at: g + 1)
        for a in p.arrangements.indices where p.arrangements[a].groupIDs.contains(old) { p.arrangements[a].groupIDs = p.arrangements[a].groupIDs.flatMap { $0 == old ? [old, n.id] : [$0] } }
    }
    /// Joins a group to the one before it.
    static func joinGroup(_ p: inout ProPresentation, _ id: String) {
        guard let g = p.groups.firstIndex(where: { $0.id == id }), g > 0 else { return }
        let into = p.groups[g - 1].id
        p.groups[g - 1].cueIDs += p.groups[g].cueIDs; p.groups.remove(at: g)
        for a in p.arrangements.indices where p.arrangements[a].groupIDs.contains(id) {
            var out: [String] = []; for x in p.arrangements[a].groupIDs { if x == id { if out.last != into { out.append(into) } } else { out.append(x) } }; p.arrangements[a].groupIDs = out
        }
    }
    static func type(_ text: String, in e: inout ProElement) { let old = RichText.styled(e), look = RichText.baseAttributes(e); RichText.store(old.retyped(as: text, empty: look), in: &e, emptyStyle: look); SlideEditor.settle(&e) }
}
