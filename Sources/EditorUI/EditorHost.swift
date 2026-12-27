import AppKit
import Combine
import Core
import ProFormat
import Render

/// One slide in the list next to the canvas.
struct HostSlide: Identifiable, Equatable {
    var id: String, name: String, slide: ProSlide, section: String, sectionID: String, color: ProColor?, isEnabled = true
}

/// Whatever the canvas is editing: a presentation, a theme, or a single slide such as a prop.
@MainActor protocol EditorHost: AnyObject {
    var undo: UndoManager { get }
    /// Fires after the content changed, by this editor or anything else.
    var changes: AnyPublisher<Void, Never> { get }
    var slides: [HostSlide] { get }
    func slide(_ id: String) -> ProSlide?
    func replace(_ id: String, with slide: ProSlide, _ action: String)
    /// Adds a slide after `id`; a copy of `slide`, or a blank one. Returns its identifier.
    func insert(_ slide: ProSlide?, after id: String?, _ action: String) -> String?
    /// Adds the slides of the pasteboard after `id`. Returns their identifiers.
    func paste(_ clip: SlideClip, after id: String?) -> [String]
    func remove(_ ids: [String])
    /// Writes the file at once, when the app is about to quit.
    func saveNow()
    var canAddSlides: Bool { get }
    /// Slides of a presentation have notes, a transition and actions; others do not.
    var document: PresentationDocument? { get }
}

extension EditorHost {
    func paste(_ clip: SlideClip, after id: String?) -> [String] {
        var made: [String] = []
        for s in clip.cues.compactMap(\.slide) { if let n = insert(s, after: made.last ?? id, "Paste slide") { made.append(n) } }
        return made
    }
}
extension UndoManager {
    /// Starts a new step for the change that follows at once, so two changes made by one key or click are undone one at a time: words typed, then the slide they were split into.
    func newStep() { if groupsByEvent, groupingLevel == 1, !isUndoing, !isRedoing { endUndoGrouping(); beginUndoGrouping() } }
}
extension PresentationDocument {
    /// `edit` as an undo step of its own.
    func step(_ name: String, _ change: (inout ProPresentation) -> Void) { var next = content; change(&next); if next != content { undo.newStep(); edit(name) { $0 = next } } }
}

@MainActor final class DocumentHost: EditorHost {
    let document: PresentationDocument?
    private var doc: PresentationDocument { document! }
    init(_ d: PresentationDocument) { document = d }
    var undo: UndoManager { doc.undo }
    var changes: AnyPublisher<Void, Never> { doc.$content.dropFirst().map { _ in () }.eraseToAnyPublisher() }
    let canAddSlides = true
    var slides: [HostSlide] {
        doc.content.sequence(arrangement: "").compactMap { g, c in
            c.slide.map { HostSlide(id: c.id, name: c.label?.text ?? "", slide: $0, section: g.name, sectionID: g.id, color: g.color, isEnabled: c.isEnabled) }
        }
    }
    func slide(_ id: String) -> ProSlide? { doc.content.cue(id)?.slide }
    func replace(_ id: String, with slide: ProSlide, _ action: String) {
        doc.step(action) { p in if let i = p.cues.firstIndex(where: { $0.id == id }) { p.cues[i].slide = slide } }
    }
    func insert(_ slide: ProSlide?, after id: String?, _ action: String) -> String? {
        var cue = ProCue.blank(size: slide?.size ?? doc.content.cues.first?.slide?.size ?? ProSize(1920, 1080))
        if let slide { cue.slide = slide.withNewIdentity() }
        add([cue], after: id, action); return cue.id
    }
    /// Whole slides: their actions, names and marks come along.
    func paste(_ clip: SlideClip, after id: String?) -> [String] {
        let new = clip.cues.map { $0.copy() }; guard !new.isEmpty else { return [] }
        add(new, after: id, new.count == 1 ? "Paste slide" : "Paste slides"); return new.map(\.id)
    }
    private func add(_ new: [ProCue], after id: String?, _ action: String) {
        doc.step(action) { p in
            if p.groups.isEmpty { p.groups = [ProGroup(name: "Verse 1", color: ProColor(0.13, 0.55, 0.60))] }
            p.cues += new
            if let id, let g = p.groups.firstIndex(where: { $0.cueIDs.contains(id) }), let at = p.groups[g].cueIDs.firstIndex(of: id) { p.groups[g].cueIDs.insert(contentsOf: new.map(\.id), at: at + 1) }
            else { p.groups[p.groups.count - 1].cueIDs += new.map(\.id) }
        }
    }
    func saveNow() { doc.saveNow() }
    func remove(_ ids: [String]) {
        doc.step(ids.count == 1 ? "Delete slide" : "Delete slides") { p in
            p.cues.removeAll { ids.contains($0.id) }
            for g in p.groups.indices where p.groups[g].cueIDs.contains(where: ids.contains) { p.groups[g].cueIDs.removeAll(where: ids.contains) }
        }
    }
}

/// A slide that lives elsewhere, for example in a prop. Keeps its own undo.
@MainActor final class SingleHost: EditorHost {
    let undo = UndoManager()
    private let changed = PassthroughSubject<Void, Never>()
    var changes: AnyPublisher<Void, Never> { changed.eraseToAnyPublisher() }
    private var content: ProSlide, title: String, save: (ProSlide) -> Void
    init(_ title: String, _ slide: ProSlide, save: @escaping (ProSlide) -> Void) { self.title = title; content = slide; self.save = save }
    var slides: [HostSlide] { [HostSlide(id: "single", name: title, slide: content, section: "", sectionID: "", color: nil)] }
    let canAddSlides = false, document: PresentationDocument? = nil
    func slide(_ id: String) -> ProSlide? { content }
    func replace(_ id: String, with slide: ProSlide, _ action: String) {
        guard slide != content else { return }
        let old = content
        undo.newStep(); undo.registerUndo(withTarget: self) { h in MainActor.assumeIsolated { h.replace(id, with: old, action) } }
        undo.setActionName(action)
        content = slide; save(slide); changed.send()
    }
    func insert(_ slide: ProSlide?, after id: String?, _ action: String) -> String? { nil }
    func remove(_ ids: [String]) {}
    func saveNow() {}
}

extension ProElement {
    /// A copy that can stand beside the original: new identifiers for the object and its builds.
    func withNewIdentity() -> (element: ProElement, builds: [String: String]) {
        var e = self, map: [String: String] = [:]
        e.id = newProID()
        if var b = e.buildIn { let n = newProID(); map[b.id] = n; b.id = n; e.buildIn = b }
        if var b = e.buildOut { let n = newProID(); map[b.id] = n; b.id = n; e.buildOut = b }
        return (e, map)
    }
}
extension ProSlide {
    func withNewIdentity() -> ProSlide {
        var s = self, builds: [String: String] = [:], ids: [String: String] = [:]
        s.id = newProID()
        var list = s.elements
        for i in list.indices { let old = list[i].id, n = list[i].withNewIdentity(); list[i] = n.element; ids[old] = n.element.id; builds.merge(n.builds) { $1 } }
        // Conditions that look at another object on the slide follow the copy.
        for i in list.indices where list[i].visibility != nil {
            var v = list[i].visibility!
            v.conditions = v.conditions.map { if case .element(let id, let name, let t) = $0, let n = ids[id] { .element(id: n, name: name, hasText: t) } else { $0 } }
            list[i].visibility = v
        }
        s.elements = list
        if !s.buildOrder.isEmpty { s.buildOrder = s.buildOrder.map { builds[$0] ?? $0 } }
        return s
    }
    func element(_ id: String) -> ProElement? { elements.first { $0.id == id } }
    /// Edits one object in place without rewriting the others.
    mutating func edit(_ id: String, _ change: (inout ProElement) -> Void) {
        var list = elements
        guard let i = list.firstIndex(where: { $0.id == id }) else { return }
        change(&list[i]); elements = list
    }
}
