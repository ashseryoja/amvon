import AppKit
import Core
import ProFormat
import Render
import SwiftUI

/// Opens a list of theme slides; picking one gives it to `apply`, with whether the whole presentation is meant.
struct ThemeButton: View {
    let context: AppContext
    var scopes = ["This slide", "Whole presentation"]
    let apply: (ProSlide, Bool) -> Void
    @State private var open = false
    var body: some View {
        Button { open = true } label: { FieldFace(text: "Apply a theme…") }.buttonStyle(.plain).accessibilityLabel("Apply a theme")
            .popover(isPresented: $open, arrowEdge: .leading) { ThemeChoice(context: context, scopes: scopes) { s, all in open = false; apply(s, all) } }
    }
}
struct ThemeChoice: View {
    let context: AppContext
    var scopes = ["This slide", "Whole presentation"]
    let apply: (ProSlide, Bool) -> Void
    @State private var all = false
    @State private var themes: [(name: String, theme: ProTheme)] = []
    var body: some View {
        VStack(spacing: 0) {
            if scopes.count > 1 { Segments($all, [.init(false, scopes[0]), .init(true, scopes[1])]).padding(DS.Space.m) } else { Text(scopes.first ?? "").font(DS.small).foregroundStyle(DS.ink3).padding(DS.Space.m) }
            if themes.isEmpty {
                EmptyState("paintpalette", "No themes yet", hint: "A theme keeps fonts, places and colours for reuse.") { Button("Open themes") { context.ui.openWindow("themes") }.buttonStyle(.ds(.outline)) }
            } else {
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: DS.Space.m) {
                        ForEach(themes, id: \.name) { t in
                            SectionLabel(t.name)
                            LazyVGrid(columns: [GridItem(.flexible(), spacing: DS.Space.m), GridItem(.flexible(), spacing: DS.Space.m)], spacing: DS.Space.m) {
                                ForEach(t.theme.slides) { s in
                                    Button { apply(s.slide, all || scopes.count < 2) } label: {
                                        VStack(alignment: .leading, spacing: 3) { SlidePicture(slide: s.slide, width: 140, media: context.workspace.mediaURL).dsCard(); Text(s.name.isEmpty ? "Untitled" : s.name).font(DS.caption).foregroundStyle(DS.ink2).lineLimit(1) }
                                    }.buttonStyle(.plain).accessibilityLabel("\(t.name), \(s.name)")
                                }
                            }
                        }
                    }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
                }
                Hairline()
                Button("Edit themes…") { context.ui.openWindow("themes") }.buttonStyle(.ds()).padding(DS.Space.xs)
            }
        }.frame(width: 316, height: 420).preferredColorScheme(.dark).foregroundStyle(DS.ink).onAppear { themes = context.workspace.themeNames().compactMap { n in context.workspace.theme(n).map { (n, $0) } } }
    }
}

/// The theme window: themes and their slides on the left, the same canvas and inspectors as for presentations.
struct ThemeWindow: View {
    @StateObject private var model: ThemeWindowModel
    @State private var renaming: String?
    @State private var deleting: String?
    @State private var newName = ""
    init(_ c: AppContext) { _model = StateObject(wrappedValue: ThemeWindowModel(c)) }
    private func create() { if let n = model.store.create("New theme") { model.open(n) } }
    var body: some View {
        Group {
            if model.store.names.isEmpty {
                EmptyState("paintpalette", "No themes yet", hint: "A theme keeps fonts, places and colours, ready to put on any presentation.") { Button("New theme", action: create).buttonStyle(.ds(.primary)) }
            } else { panes }
        }
        .background(WindowUndo { model.host?.undo })
        .alert("Rename theme", isPresented: Binding(get: { renaming != nil }, set: { if !$0 { renaming = nil } })) {
            TextField("Name", text: $newName); Button("Cancel", role: .cancel) {}; Button("Rename") { if let n = renaming { model.rename(n, newName) } }
        }
        .alert("Delete “\(deleting ?? "")”?", isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } })) {
            Button("Cancel", role: .cancel) {}; Button("Move to Trash", role: .destructive) { if let n = deleting { model.delete(n) } }
        } message: { let u = deleting.map(model.store.uses) ?? []; Text(u.isEmpty ? "It goes to the Trash." : "Still used by \(u.joined(separator: ", ")). They will show slides in their own style.") }
        .onDisappear { model.editor?.endTyping(); model.editor?.flush(); model.host?.save() }
    }
    private var panes: some View {
        HStack(spacing: 0) {
            VStack(spacing: 0) {
                PanelHeader("Themes") { IconButton("plus", "New theme", action: create) }
                    ScrollView {
                        LazyVStack(spacing: 2) {
                            ForEach(model.store.names, id: \.self) { n in
                                Button { model.open(n) } label: { HStack(spacing: DS.Space.m) { Image(systemName: "paintpalette").foregroundStyle(DS.ink3); Text(n).lineLimit(1) }.dsRow(selected: n == model.host?.name) }.buttonStyle(.plain)
                                    .contextMenu {
                                        Button("Rename…") { newName = n; renaming = n }; Button("Duplicate") { model.host?.save(); if let c = model.store.duplicate(n) { model.open(c) } }
                                        Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([model.store.file(n)]) }; Divider(); Button("Delete…", role: .destructive) { deleting = n }
                                    }
                            }
                        }.padding(.horizontal, DS.Space.m)
                    }.frame(maxHeight: 220)
                    Hairline()
                    if let e = model.editor { SlideColumn(editor: e, rename: { id, name in model.host?.rename(id, name) }, move: { model.host?.move($0, $1) }) }
                if let e = model.store.error ?? model.host?.error { Text(e).font(DS.small).foregroundStyle(DS.bad).padding(DS.Space.m) }
            }.frame(width: 220)
            Hairline(vertical: true)
            if let e = model.editor {
                EditorPanes(editor: e, extra: AnyView(ThemeUse(model: model, documents: model.context.documents))).id(ObjectIdentifier(e))
            } else { Spacer() }
        }
    }
}
@MainActor final class ThemeWindowModel: ObservableObject {
    let context: AppContext, store: ThemeStore
    @Published private(set) var host: ThemeHost?
    @Published private(set) var editor: SlideEditor?
    private var bag: [Any] = [], hostBag: Any?
    init(_ c: AppContext) {
        context = c; store = ThemeStore(c.workspace)
        bag = [store.objectWillChange.sink { [weak self] in self?.objectWillChange.send() }]
        if let n = store.names.first { open(n) }
    }
    func open(_ n: String?) {
        guard n != host?.name || n == nil else { return }
        editor?.endTyping(); editor?.flush(); host?.save()
        host = n.flatMap { ThemeHost($0, store) }; hostBag = host?.objectWillChange.sink { [weak self] in self?.objectWillChange.send() }; editor = host.map { SlideEditor(context, $0) }
    }
    func rename(_ n: String, _ to: String) { let open = host?.name == n; if open { editor?.endTyping(); editor?.flush(); host?.save() }; if let r = store.rename(n, to: to), open { host = nil; self.open(r) } }
    func delete(_ n: String) { if host?.name == n { editor?.endTyping(); editor?.flush(); host?.save(); host = nil; editor = nil }; store.delete(n); if host == nil { open(store.names.first) } }
    func apply(selected: Bool) { guard let d = context.documents.current, let e = editor else { return }; e.endTyping(); e.flush(); Themes.apply(e.slide, to: d, cues: selected ? Array(context.documents.selectedCues) : nil) }
}
/// Puts the slide being edited on the open presentation.
private struct ThemeUse: View {
    let model: ThemeWindowModel
    @ObservedObject var documents: DocumentStore
    var body: some View {
        let n = documents.selectedCues.count, name = documents.current?.url.deletingPathExtension().lastPathComponent
        Menu {
            if let name { Section(name) { Button(n == 1 ? "To the chosen slide" : "To \(n) chosen slides") { model.apply(selected: true) }.disabled(n == 0); Button("To the whole presentation") { model.apply(selected: false) } } } else { Text("Open a presentation in Show first") }
        } label: { HStack(spacing: DS.Space.s) { Text("Apply"); Image(systemName: "chevron.down").font(DS.caption) }.font(DS.strong).padding(.horizontal, DS.Space.l).frame(height: DS.Height.control).overlay { Capsule(style: .circular).strokeBorder(DS.line2) }.contentShape(.capsule) }
            .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).help("Put this look on the open presentation").accessibilityLabel("Apply this look")
    }
}

/// Gives a window its own Undo, so ⌘Z there does not reach into the open presentation.
struct WindowUndo: NSViewRepresentable {
    let manager: @MainActor () -> UndoManager?
    final class Delegate: NSObject, NSWindowDelegate { var manager: @MainActor () -> UndoManager?; init(_ m: @escaping @MainActor () -> UndoManager?) { manager = m }; func windowWillReturnUndoManager(_ w: NSWindow) -> UndoManager? { manager() } }
    final class Hook: NSView { var delegate: Delegate?; override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if let w = window, w.delegate == nil { w.delegate = delegate } } }
    func makeNSView(context: Context) -> Hook { let h = Hook(); h.delegate = Delegate(manager); return h }
    func updateNSView(_ v: Hook, context: Context) { v.delegate?.manager = manager }
}
