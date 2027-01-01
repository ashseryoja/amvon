import SwiftUI
import Core
import Render
import ProFormat

/// Where the Live tools window is, so panels can point it at an item.
@MainActor final class Router: ObservableObject {
    enum Section: String, CaseIterable, Hashable { case timers, props, macros
        var title: String { switch self { case .timers: "Timers"; case .props: "Props"; case .macros: "Macros" } }
        var one: String { switch self { case .timers: "timer"; case .props: "prop"; case .macros: "macro" } }
        var symbol: String { switch self { case .timers: "timer"; case .props: "seal"; case .macros: "bolt" } }
        /// What is dragged, the same in the panels and in the window.
        var kind: String { "live-\(rawValue)" }
    }
    struct Item: Identifiable, Equatable { var section: Section, id: String }
    static let windowID = "live-tools"
    @Published var section = Section.timers
    @Published var selection: [Section: String] = [:]
    /// Waiting for a yes.
    @Published var deleting: Item?
    @Published var isCopyingSlide = false
    /// The timers panel shows how timers look on the screen instead of the list.
    @Published var isEditingLook = false
    var open: () -> Void = {}, showTimers: () -> Void = {}
    func editLook() { isEditingLook = true; showTimers() }
    func edit(_ s: Section, _ id: String?) { section = s; if let id { selection[s] = id }; open() }
}

/// Questions that can come from a panel or from the window; whichever is in front asks them.
struct Questions: ViewModifier {
    let tools: LiveTools
    @ObservedObject var router: Router
    @Environment(\.controlActiveState) private var active
    func body(content: Content) -> some View {
        let item = router.deleting, n = item.map(tools.uses) ?? 0
        content.alert("Delete “\(item.map(tools.name) ?? "")”?", isPresented: Binding(get: { router.deleting != nil && active == .key }, set: { if !$0 { router.deleting = nil } })) {
            Button("Cancel", role: .cancel) {}; Button("Delete", role: .destructive) { if let item { tools.delete(item) } }
        } message: {
            Text([item?.section == .macros ? "Slides that use it will do nothing." : nil, n > 0 ? "\(n) macro\(n == 1 ? " uses" : "s use") it and will skip that step." : nil].compactMap { $0 }.joined(separator: " "))
        }.sheet(isPresented: Binding(get: { router.isCopyingSlide && active == .key }, set: { router.isCopyingSlide = $0 })) { SlideCopySheet(tools: tools) }
    }
}

struct LiveToolsWindow: View {
    let tools: LiveTools
    @ObservedObject var router: Router
    @ObservedObject private var settings: LiveToolsSettings
    @ObservedObject private var timers: Store<TimerSpec>
    @ObservedObject private var props: Store<PropSpec>
    @ObservedObject private var macros: Store<MacroSpec>
    init(_ t: LiveTools) { tools = t; router = t.router; settings = t.settings; let w = t.context.workspace; timers = w.timers; props = w.props; macros = w.macros }
    private struct Row: Identifiable { var id: String, name: String, detail: String, symbol: String, color: Color, collection: String }
    private var rows: [Row] {
        switch router.section {
        case .timers: timers.items.map { Row(id: $0.id.uuidString, name: $0.name, detail: $0.summary, symbol: "timer", color: DS.ink3, collection: "") }
        case .props: props.items.map { Row(id: $0.id.uuidString, name: $0.name, detail: "", symbol: "seal", color: DS.ink3, collection: $0.collection) }
        case .macros: macros.items.map { Row(id: $0.id, name: $0.name, detail: "", symbol: Symbols.exists($0.symbol) ? $0.symbol : "bolt", color: $0.color.ui, collection: $0.collection) }
        }
    }
    private var collections: [String] { tools.collections(router.section) }
    var body: some View {
        let list = rows, current = list.first { $0.id == router.selection[router.section] } ?? list.first
        VStack(spacing: 0) {
            HStack { Spacer(); Segments($router.section, Router.Section.allCases.map { .init($0, $0.title, symbol: $0.symbol) }); Spacer() }.padding(DS.Space.m)
            Hairline()
            HStack(spacing: 0) {
                VStack(spacing: 0) {
                    ScrollView { LazyVStack(alignment: .leading, spacing: 2) { ForEach(collections, id: \.self) { c in
                        if collections.count > 1 { header(c) }
                        let mine = list.filter { $0.collection == c || collections.count == 1 }, ids = mine.map(\.id)
                        ForEach(mine) { row($0, current?.id == $0.id, ids) }
                    } }.padding(DS.Space.s) }
                    Hairline(); bar(current?.id)
                }.frame(width: 220)
                Hairline(vertical: true)
                Group {
                    if let current { editor(current.id).id("\(router.section)/\(current.id)") }
                    else { EmptyState(router.section.symbol, "No \(router.section.title.lowercased()) yet", hint: "Add the first one.") { if router.section == .props { Button("Add text") { NewPropMenu(tools: tools).text() }.buttonStyle(.ds(.primary)); Button("Add picture…") { NewPropMenu(tools: tools).picture() }.buttonStyle(.ds(.outline)) } else { Button("Add \(router.section.one)", action: add).buttonStyle(.ds(.primary)) } } }
                }.frame(maxWidth: .infinity, maxHeight: .infinity)
            }
        }.modifier(Questions(tools: tools, router: router)).background(WindowUndo { [undo = tools.context.undo] in undo.lists })
    }
    private func header(_ c: String) -> some View {
        let s = router.section
        return HStack {
            SectionLabel(c)
            IconMenu("ellipsis", "Collection \(c)") {
                Button("Rename…") { renaming = c }; Button("Move up") { tools.raiseCollection(s, c) }.disabled(collections.first == c)
                if let n = tools.neighbour(of: c, s) { Divider(); Button("Remove, and move its items to “\(n)”") { tools.removeCollection(s, c) } }
            }.popover(isPresented: Binding { renaming == c } set: { if !$0 { renaming = nil } }, arrowEdge: .bottom) { NamePrompt("Collection name", name: c) { tools.renameCollection(s, c, to: $0) } }
        }.padding(.leading, DS.Space.m).padding(.top, DS.Space.m)
            .takesDragged(s.kind) { tools.move(s, $0, before: nil, into: c) }
    }
    @State private var renaming: String?
    private func row(_ r: Row, _ on: Bool, _ ids: [String]) -> some View {
        let s = router.section
        return Button { router.selection[s] = r.id } label: {
            HStack(spacing: DS.Space.m) {
                Image(systemName: r.symbol).foregroundStyle(r.color).frame(width: 18)
                VStack(alignment: .leading, spacing: 1) { Text(r.name.isEmpty ? "Untitled" : r.name).lineLimit(1); if !r.detail.isEmpty { Text(r.detail).font(DS.caption).foregroundStyle(DS.ink3).lineLimit(1) } }
            }.padding(.vertical, r.detail.isEmpty ? 0 : DS.Space.xs).dsRow(selected: on)
        }.buttonStyle(.plain).reorderable(s.kind, r.id, among: ids) { move($0, before: $1, in: r.collection) }
            .contextMenu {
                Button("Move up") { step(r, -1, ids) }.disabled(r.id == ids.first); Button("Move down") { step(r, 1, ids) }.disabled(r.id == ids.last); Divider()
                Button("Duplicate") { tools.duplicate(s, r.id) }; Button("Delete…") { router.deleting = .init(section: s, id: r.id) }
            }
    }
    private func step(_ r: Row, _ d: Int, _ ids: [String]) {
        guard let i = ids.firstIndex(of: r.id), ids.indices.contains(i + d) else { return }
        if d < 0 { move(r.id, before: ids[i + d], in: r.collection) } else { move(ids[i + d], before: r.id, in: r.collection) }
    }
    private func move(_ id: String, before other: String?, in collection: String) { tools.move(router.section, id, before: other, into: collections.count > 1 ? collection : nil) }
    private func bar(_ id: String?) -> some View {
        HStack(spacing: DS.Space.xs) {
            if router.section == .props { NewPropMenu(tools: tools) } else { IconButton("plus", "Add \(router.section.one)", action: add) }
            IconButton("plus.square.on.square", "Duplicate") { if let id { tools.duplicate(router.section, id) } }.disabled(id == nil)
            Spacer()
            IconButton("trash", "Delete") { if let id { router.deleting = .init(section: router.section, id: id) } }.disabled(id == nil)
        }.padding(DS.Space.s)
    }
    private func add() {
        let s = router.section
        switch s {
        case .timers: router.selection[s] = tools.addTimer().uuidString; case .props: break
        case .macros: router.selection[s] = tools.addMacro()
        }
    }
    @ViewBuilder private func editor(_ id: String) -> some View {
        let c = tools.context
        switch router.section {
        case .timers: if let t = timers.items.first(where: { $0.id.uuidString == id }) { ScrollView { TimerEditor(tools: tools, settings: settings, live: c.live, engine: tools.engine, spec: timers.binding(t, "Change timer", c.undo)) } }
        case .props: if let p = props.items.first(where: { $0.id.uuidString == id }) { PropEditor(tools: tools, settings: settings, timers: timers, live: c.live, spec: props.binding(p, "Change prop", c.undo), collections: collections) }
        case .macros: if let m = macros.items.first(where: { $0.id == id }) { ScrollView { MacroEditor(tools: tools, settings: settings, spec: macros.binding(m, "Change macro", c.undo), collections: collections) } }
        }
    }
}

/// Appears in the toolbar only when something went wrong.
struct ProblemBadge: View {
    let tools: LiveTools
    @ObservedObject var problems: Problems
    @State private var open = false
    var body: some View {
        if !problems.items.isEmpty {
            Button { open = true } label: { Label("\(problems.items.count)", systemImage: "exclamationmark.triangle").foregroundStyle(DS.warn) }.buttonStyle(.ds(.outline)).help(problems.items.count == 1 ? problems.items[0].title : "\(problems.items.count) things went wrong").accessibilityLabel("\(problems.items.count) problems")
                .popover(isPresented: $open, arrowEdge: .bottom) { ProblemList(tools: tools, problems: problems) }
        }
    }
}
struct ProblemList: View {
    let tools: LiveTools
    @ObservedObject var problems: Problems
    var body: some View {
        VStack(spacing: 0) {
            PanelHeader("Needs attention") { Button("Dismiss all") { problems.dismissAll() }.buttonStyle(.ds()) }
            ScrollView { VStack(alignment: .leading, spacing: DS.Space.l) { ForEach(problems.items) { p in
                if p.id != problems.items.first?.id { Hairline() }
                VStack(alignment: .leading, spacing: DS.Space.xs) {
                    HStack(alignment: .top) { Text(p.title).font(DS.strong).fixedSize(horizontal: false, vertical: true); Spacer(minLength: DS.Space.s); IconButton("xmark", "Dismiss") { problems.dismiss(p.id) } }
                    Text(p.detail).font(DS.small).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true)
                    if let id = p.macroID { Button("Create this macro") { tools.router.edit(.macros, tools.addMacro(id: id, name: p.macroName)) }.buttonStyle(.ds(.outline)).padding(.top, DS.Space.xs) }
                }
            } }.padding([.horizontal, .bottom], DS.Space.l) }.frame(maxHeight: 360)
        }.frame(width: 340).background(DS.panel).foregroundStyle(DS.ink)
    }
}

struct LiveToolsSettingsPage: View {
    let tools: LiveTools
    @ObservedObject var settings: LiveToolsSettings
    var body: some View {
        let d = $settings.config.defaults
        VStack(alignment: .leading, spacing: DS.Space.m) {
            SectionLabel("New timers")
            Field("Length") { LengthField("Length", d.timerSeconds) }
            Toggle("Keep counting past the end", isOn: d.timerOverrun).toggleStyle(.ds)
            Field("Look on the screen") { Button("Change…") { tools.router.editLook() }.buttonStyle(.ds(.outline)).help("Opens the look of timers in the Timers panel") }
            SectionLabel("New props").padding(.top, DS.Space.xl)
            Field("Transition") { TransitionFields(d.propTransition, look: .pill).fixedSize() }
            OptionalLength("Hide by themselves", d.propAutoClear)
            SectionLabel("All props").padding(.top, DS.Space.xl)
            Toggle("Show one prop at a time", isOn: $settings.config.onePropAtATime).toggleStyle(.ds)
        }
    }
}
