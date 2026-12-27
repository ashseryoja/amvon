import AppKit
import Combine
import Core
import ProFormat
import Render
import SwiftUI

/// The song as text: one row per slide, in file order, each of its text boxes ready for typing.
@MainActor final class ReflowModel: ObservableObject {
    struct Box: Identifiable, Equatable { var id: String, name: String, text: String }
    struct Row: Identifiable, Equatable { var id: String, number: Int, group: ProGroup, opens: Bool, slide: ProSlide, boxes: [Box], isEnabled: Bool, overflows: Bool }
    struct Place: Equatable { var row: String, box: String, at: Int }
    let context: AppContext, doc: PresentationDocument
    @Published private(set) var rows: [Row] = []
    /// Where the cursor should go next, and where it is.
    @Published var goes: Place?
    @Published private(set) var cursor: Place?
    private var typed: [String: [String: NSAttributedString]] = [:], pause: DispatchWorkItem?, bag: Set<AnyCancellable> = []
    lazy var undo = FlushingUndo { [weak self] in self?.flush() }

    init(_ c: AppContext, _ d: PresentationDocument) {
        context = c; doc = d; load()
        d.$content.dropFirst().receive(on: DispatchQueue.main).sink { [weak self] _ in self?.load() }.store(in: &bag)
        NotificationCenter.default.publisher(for: NSApplication.willTerminateNotification).sink { [weak self] _ in MainActor.assumeIsolated { self?.flush(); self?.doc.saveNow() } }.store(in: &bag)
    }
    private func load() {
        var n = 0, known = Dictionary(rows.map { ($0.id, $0) }, uniquingKeysWith: { a, _ in a }), out: [Row] = []
        for (g, c) in doc.content.sequence(arrangement: "") {
            guard let s = c.slide else { continue }; n += 1
            let opens = out.last?.group.id != g.id
            if var old = known[c.id], old.slide == s { old.number = n; old.group = g; old.opens = opens; old.isEnabled = c.isEnabled; out.append(old); known[c.id] = nil } else {
                out.append(Row(id: c.id, number: n, group: g, opens: opens, slide: s, boxes: ReflowTools.boxes(s).map { Box(id: $0.id, name: $0.name, text: RichText.plain($0)) }, isEnabled: c.isEnabled, overflows: s.elements.contains { !$0.isHidden && RichText.overflows($0) }))
            }
            // Words still being typed stay on screen until they are saved.
            if let t = typed[c.id], let i = out.indices.last { for (e, s) in t { if let j = out[i].boxes.firstIndex(where: { $0.id == e }) { out[i].boxes[j].text = s.string } } }
        }
        if out != rows { rows = out }
    }

    // MARK: Typing
    func type(_ row: String, _ box: String, _ text: String) {
        guard let e = doc.content.cue(row)?.slide?.element(box) else { return }
        // Letter by letter, so every change takes the look of the words it stands next to.
        typed[row, default: [:]][box] = (typed[row]?[box] ?? RichText.styled(e)).retyped(as: text, empty: RichText.baseAttributes(e))
        if let i = rows.firstIndex(where: { $0.id == row }), let j = rows[i].boxes.firstIndex(where: { $0.id == box }) { rows[i].boxes[j].text = text }
        pause?.cancel(); let w = DispatchWorkItem { [weak self] in MainActor.assumeIsolated { self?.flush() } }; pause = w; DispatchQueue.main.asyncAfter(deadline: .now() + 0.7, execute: w)
    }
    func flush() {
        pause?.cancel(); pause = nil; guard !typed.isEmpty else { return }
        let all = typed; typed = [:]
        doc.step("Edit text") { p in for i in p.cues.indices { if let t = all[p.cues[i].id], var s = p.cues[i].slide { for (e, words) in t { s.edit(e) { ReflowTools.put(words, in: &$0); SlideEditor.settle(&$0) } }; p.cues[i].slide = s } } }
        load()
    }
    func moved(_ row: String, _ box: String, _ at: Int) { let p = Place(row: row, box: box, at: at); if cursor != p { cursor = p } }

    // MARK: Dividing and joining
    func split(at place: Place? = nil) {
        guard let c = place ?? cursor else { return }; flush(); var new: String?
        doc.step("Split slide") { new = ReflowTools.split(&$0, cue: c.row, element: c.box, at: c.at) }
        load(); if let new, let r = rows.first(where: { $0.id == new }), let old = rows.first(where: { $0.id == c.row }) { go(r, old.boxes.firstIndex { $0.id == c.box } ?? 0, 0) }
    }
    /// Joins a slide to the one before it, within its group.
    func join(_ row: String) {
        guard let i = rows.firstIndex(where: { $0.id == row }), i > 0, rows[i].group.id == rows[i - 1].group.id else { NSSound.beep(); return }
        let into = rows[i - 1].id; flush(); var at: Int?
        doc.step("Join slides") { at = ReflowTools.join(&$0, into, row) }
        load(); if let r = rows.first(where: { $0.id == into }) { go(r, 0, at ?? 0) }
    }
    func canJoin(_ row: String?) -> Bool { guard let i = rows.firstIndex(where: { $0.id == row }), i > 0 else { return false }; return rows[i].group.id == rows[i - 1].group.id }
    private func go(_ r: Row, _ box: Int, _ at: Int) { guard r.boxes.indices.contains(box) else { return }; goes = Place(row: r.id, box: r.boxes[box].id, at: at) }

    /// Keys that lead out of a text. Returns false to let the text view act as usual.
    func leave(_ l: PlainEditor.Leave, _ row: String, _ box: String, _ r: NSRange) -> Bool {
        guard let i = rows.firstIndex(where: { $0.id == row }), let j = rows[i].boxes.firstIndex(where: { $0.id == box }) else { return false }
        func step(_ d: Int, end: Bool) -> Bool {
            var (a, b) = (i, j + d)
            if !rows[a].boxes.indices.contains(b) { a += d; guard rows.indices.contains(a), !rows[a].boxes.isEmpty else { return false }; b = d > 0 ? 0 : rows[a].boxes.count - 1 }
            go(rows[a], b, end ? rows[a].boxes[b].text.utf16.count : 0); return true
        }
        switch l {
        case .split: split(at: Place(row: row, box: box, at: r.location)); return true
        case .joinBefore: join(row); return true
        case .joinAfter: if rows.indices.contains(i + 1) { join(rows[i + 1].id) }; return true
        case .up, .before: return step(-1, end: true)
        case .down, .after: return step(1, end: false)
        case .next: _ = step(1, end: false); return true
        case .previous: _ = step(-1, end: false); return true
        }
    }
    /// Pasted text with empty lines becomes several slides.
    func paste(_ s: String, _ row: String, _ box: String, _ r: NSRange) -> Bool {
        let text = s.replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n")
        let parts = text.replacingOccurrences(of: "\\n[ \\t]*\\n\\s*", with: "\u{1}", options: .regularExpression).split(separator: "\u{1}").map { $0.trimmingCharacters(in: .newlines) }.filter { !$0.isEmpty }
        guard parts.count > 1, let old = rows.first(where: { $0.id == row })?.boxes.first(where: { $0.id == box })?.text else { return false }
        flush(); let n = old as NSString, all = n.replacingCharacters(in: r, with: parts.joined(separator: "\n")); var last: String?
        doc.step("Paste text") { p in
            guard let i = p.cues.firstIndex(where: { $0.id == row }), var s = p.cues[i].slide else { return }
            s.edit(box) { ReflowTools.type(all, in: &$0) }; p.cues[i].slide = s
            // From the end, so the first slide keeps its place while the others are cut off after it.
            var at = r.location + parts.joined(separator: "\n").utf16.count
            for k in stride(from: parts.count - 1, to: 0, by: -1) { at -= parts[k].utf16.count; let new = ReflowTools.split(&p, cue: row, element: box, at: at); if last == nil { last = new }; at -= 1 }
        }
        load(); if let last, let r = rows.first(where: { $0.id == last }) { go(r, 0, r.boxes.first?.text.utf16.count ?? 0) }
        return true
    }

    // MARK: Groups and slides
    func startGroup(_ row: String, _ c: NamedColor) { flush(); doc.step("Change group") { ReflowTools.startGroup(&$0, at: row, name: c.name, color: c.color) } }
    func joinGroup(_ id: String) { flush(); doc.step("Join groups") { ReflowTools.joinGroup(&$0, id) } }
    func add(after row: String) {
        flush(); let e = SlideEditor(context, DocumentHost(doc), slide: row); e.addSlide(); load()
        if let r = rows.first(where: { $0.id == e.slideID }) { go(r, 0, 0) }
    }
    func delete(_ row: String) { flush(); guard rows.count > 1 else { return }; DocumentHost(doc).remove([row]) }
}
/// Saves words still being typed before the presentation undoes, so the last typing is what goes first.
final class FlushingUndo: UndoManager, @unchecked Sendable {
    private let flush: @MainActor () -> Void
    init(_ f: @escaping @MainActor () -> Void) { flush = f; super.init() }
    override var canUndo: Bool { MainActor.assumeIsolated { flush() }; return false }
    override var canRedo: Bool { MainActor.assumeIsolated { flush() }; return false }
}

/// Main mode “Reflow”.
struct ReflowMode: View {
    let context: AppContext
    @ObservedObject private var documents: DocumentStore
    init(_ c: AppContext) { context = c; documents = c.documents }
    var body: some View {
        if let d = documents.current { ReflowView(context, d).id(d.id) } else {
            EmptyState("text.justify.left", "No presentation open", hint: "Choose one in Show to edit all its words at once.") { Button("Go to Show") { context.ui.mode = "show" }.buttonStyle(.ds(.primary)) }
        }
    }
}
struct ReflowView: View {
    @StateObject private var model: ReflowModel
    @AppStorage("reflow.size") private var size = 16.0
    init(_ c: AppContext, _ d: PresentationDocument) { _model = StateObject(wrappedValue: ReflowModel(c, d)) }
    init(_ m: ReflowModel) { _model = StateObject(wrappedValue: m) }
    var body: some View {
        VStack(spacing: 0) {
            PanelHeader(model.doc.url.deletingPathExtension().lastPathComponent, detail: "\(model.rows.count) slides") {
                IconButton("textformat.size.smaller", "Smaller text here") { size = max(12, size - 2) }; IconButton("textformat.size.larger", "Larger text here") { size = min(32, size + 2) }
                Button("Join with previous") { if let c = model.cursor { model.join(c.row) } }.buttonStyle(.ds(.outline)).disabled(!model.canJoin(model.cursor?.row)).help("Backspace at the start of a slide")
                Button("Split here") { model.split() }.buttonStyle(.ds(.primary)).disabled(model.cursor == nil).help("Option-Return at the cursor")
            }
            Hairline()
            if model.rows.isEmpty { EmptyState("text.justify.left", "No slides yet", hint: "Add a slide in Edit, then type its words here.") } else {
                ScrollViewReader { r in
                    ScrollView {
                        LazyVStack(alignment: .leading, spacing: 0) { ForEach(model.rows) { row in ReflowRow(model: model, row: row, size: size).id(row.id) } }.padding(.horizontal, DS.Space.xl).padding(.vertical, DS.Space.m).frame(maxWidth: 1100).frame(maxWidth: .infinity)
                    }.onChange(of: model.goes) { if let g = model.goes { r.scrollTo(g.row) } }
                        .onAppear { if let id = model.context.documents.selectedCues.first(where: { id in model.rows.contains { $0.id == id } }) { r.scrollTo(id, anchor: .center) } }
                }
            }
        }.onDisappear { model.flush() }
    }
}
private struct ReflowRow: View {
    @ObservedObject var model: ReflowModel
    let row: ReflowModel.Row, size: Double
    @State private var hovering = false
    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            if row.opens { heading.padding(.top, row.number == 1 ? DS.Space.s : DS.Space.xxl).padding(.bottom, DS.Space.m) } else {
                Hairline().overlay(alignment: .leading) {
                    if hovering { Button { model.join(row.id) } label: { Label("Join", systemImage: "arrow.up.to.line").font(DS.caption).foregroundStyle(DS.ink2).padding(.horizontal, DS.Space.m).frame(height: 22).background(DS.panel, in: .capsule).overlay { Capsule(style: .circular).strokeBorder(DS.line2) } }.buttonStyle(.plain).padding(.leading, 60).help("Join this slide with the one above") }
                }.padding(.vertical, DS.Space.m).zIndex(1)
            }
            HStack(alignment: .top, spacing: DS.Space.xl) {
                VStack(alignment: .leading, spacing: 3) {
                    SlidePicture(slide: row.slide, width: 168, media: model.context.workspace.mediaURL).frame(width: 168).dsCard(selected: model.cursor?.row == row.id).opacity(row.isEnabled ? 1 : 0.32)
                    HStack { Text("\(row.number)").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink3); if row.overflows { Label("Does not fit", systemImage: "exclamationmark.triangle").font(DS.caption).foregroundStyle(DS.warn) } }
                }
                VStack(alignment: .leading, spacing: DS.Space.s) {
                    if row.boxes.isEmpty { Text("No text on this slide").font(DS.small).foregroundStyle(DS.ink4).frame(minHeight: 40) }
                    ForEach(Array(row.boxes.enumerated()), id: \.element.id) { i, b in
                        if row.boxes.count > 1, !b.name.isEmpty { Text(b.name).font(DS.caption).foregroundStyle(DS.ink4) }
                        PlainEditor(label: "Slide \(row.number)\(b.name.isEmpty ? "" : ", \(b.name)")", text: b.text, size: i == 0 ? size : max(12, size - 2), color: i == 0 ? DS.ink : DS.ink3, minLines: 1, focus: model.goes.flatMap { $0.row == row.id && $0.box == b.id ? $0.at : nil },
                                    changed: { model.type(row.id, b.id, $0) }, leaves: { model.leave($0, row.id, b.id, $1) },
                                    focused: { on in if on { DispatchQueue.main.async { if model.goes?.row == row.id, model.goes?.box == b.id { model.goes = nil } } } }, moved: { model.moved(row.id, b.id, $0.location) }, pasted: { model.paste($0, row.id, b.id, $1) }, undo: { model.undo })
                    }
                }.frame(maxWidth: .infinity, alignment: .leading)
            }.contentShape(.rect).contextMenu { menu }
        }.onHover { hovering = $0 }
    }
    private var heading: some View {
        Menu { groups; if let first = model.rows.first, first.group.id != row.group.id { Divider(); Button("Join with the group above") { model.joinGroup(row.group.id) } } } label: {
            HStack(spacing: DS.Space.s) { Circle().fill(row.group.color?.ui ?? DS.ink4).frame(width: 9, height: 9); Text(row.group.name.isEmpty ? "No group" : row.group.name).font(DS.display(13)).foregroundStyle(DS.ink); Image(systemName: "chevron.down").font(DS.caption).foregroundStyle(DS.ink3) }.frame(minHeight: 28).contentShape(.rect)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).help("Change the group").accessibilityLabel("Group \(row.group.name)")
    }
    private var groups: some View { ForEach(model.context.workspace.groupColors.items, id: \.self) { g in Button(g.name) { model.startGroup(row.id, g) } } }
    @ViewBuilder private var menu: some View {
        Menu(row.opens ? "Change group" : "Start a group here") { groups }
        Button("Join with previous") { model.join(row.id) }.disabled(!model.canJoin(row.id)); Divider()
        Button("Add slide after") { model.add(after: row.id) }; Button("Delete slide", role: .destructive) { model.delete(row.id) }.disabled(model.rows.count < 2)
    }
}
