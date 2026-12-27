import SwiftUI
import Core
import Render
import ProFormat

/// Where the Live tools window is, so panels can point it at an item.
@MainActor final class Router: ObservableObject {
    enum Section: String, CaseIterable, Hashable { case timers, messages, props, macros, clear
        var title: String { switch self { case .timers: "Timers"; case .messages: "Messages"; case .props: "Props"; case .macros: "Macros"; case .clear: "Clear groups" } }
        var one: String { switch self { case .timers: "timer"; case .messages: "message"; case .props: "prop"; case .macros: "macro"; case .clear: "clear group" } }
        var symbol: String { switch self { case .timers: "timer"; case .messages: "text.bubble"; case .props: "seal"; case .macros: "bolt"; case .clear: "xmark.circle" } }
    }
    struct Item: Identifiable, Equatable { var section: Section, id: String }
    static let windowID = "live-tools"
    @Published var section = Section.timers
    @Published var selection: [Section: String] = [:]
    /// Waiting for a yes.
    @Published var deleting: Item?
    @Published var isCopyingSlide = false
    var open: () -> Void = {}
    func edit(_ s: Section, _ id: String?) { section = s; if let id { selection[s] = id }; open() }
}

extension LiveTools {
    private var ws: Workspace { context.workspace }
    private func free(_ base: String, _ used: [String]) -> String { var n = 2, name = base; while used.contains(name) { name = "\(base) \(n)"; n += 1 }; return name }

    @discardableResult func addTimer() -> UUID {
        let d = settings.config.defaults
        var t = TimerSpec(name: free("Timer", ws.timers.items.map(\.name)), kind: .countdown(seconds: d.timerSeconds)); t.allowsOverrun = d.timerOverrun
        ws.timers.items.append(t); settings.setStyle(d.timerStyle, for: t.id); return t.id
    }
    @discardableResult func addMessage() -> UUID {
        let d = settings.config.defaults
        var m = MessageSpec(name: free("Message", ws.messages.items.map(\.name)), template: "{Text}"); m.autoClearAfter = d.messageAutoClear; m.themeSlide = d.messageTheme
        ws.messages.items.append(m); settings.setOptions(MessageOptions(startsTimers: d.messageStartsTimers), for: m.id); return m.id
    }
    @discardableResult func addProp(_ name: String, _ slide: ProSlide) -> UUID {
        let d = settings.config.defaults
        var p = PropSpec(name: free(name, ws.props.items.map(\.name)), slide: slide.raw.encoded()); p.transition = d.propTransition; p.autoClearAfter = d.propAutoClear
        if let c = settings.config.propCollections.first ?? ws.props.items.last?.collection { p.collection = c }
        ws.props.items.append(p); return p.id
    }
    /// `id` and `name` are given when a song already refers to a macro nobody has.
    @discardableResult func addMacro(id: String? = nil, name: String? = nil, collection: String? = nil) -> String {
        var m = MacroSpec(name: name.flatMap { $0.isEmpty ? nil : $0 } ?? free("Macro", ws.macros.items.map(\.name))); m.symbol = "bolt"; m.color = ProColor(0.55, 0.62, 0.95)
        if let id, !id.isEmpty { m.id = id }
        if let c = collection ?? settings.config.macroCollections.first ?? ws.macros.items.last?.collection { m.collection = c }
        ws.macros.items.append(m); return m.id
    }
    @discardableResult func addClearGroup() -> UUID { let g = ClearGroupSpec(name: free("Clear", ws.clearGroups.items.map(\.name)), layers: [.slide]); ws.clearGroups.items.append(g); return g.id }

    func duplicate(_ s: Router.Section, _ id: String) {
        func copy<T: Identifiable & Codable & Equatable>(_ store: Store<T>, _ match: (T) -> Bool, _ change: (inout T) -> Void) { if let i = store.items.firstIndex(where: match) { var n = store.items[i]; change(&n); store.items.insert(n, at: i + 1) } }
        let new = UUID(), key = new.uuidString
        switch s {
        case .timers: copy(ws.timers, { $0.id.uuidString == id }) { $0.id = new; $0.name += " copy" }; settings.config.timerStyles[key] = settings.config.timerStyles[id]
        case .messages: copy(ws.messages, { $0.id.uuidString == id }) { $0.id = new; $0.name += " copy" }; settings.config.messageOptions[key] = settings.config.messageOptions[id]
        case .props: copy(ws.props, { $0.id.uuidString == id }) { $0.id = new; $0.name += " copy" }
        case .macros: copy(ws.macros, { $0.id == id }) { $0.id = key; $0.name += " copy" }
        case .clear: copy(ws.clearGroups, { $0.id.uuidString == id }) { $0.id = new; $0.name += " copy" }; settings.config.clearColors[key] = settings.config.clearColors[id]
        }
        router.selection[s] = key
    }
    func delete(_ i: Router.Item) {
        var c = settings.config
        switch i.section {
        case .timers: ws.timers.items.removeAll { $0.id.uuidString == i.id }; c.timerStyles[i.id] = nil
        case .messages: ws.messages.items.removeAll { $0.id.uuidString == i.id }; c.messageOptions[i.id] = nil
        case .props: ws.props.items.removeAll { $0.id.uuidString == i.id }
        case .macros: ws.macros.items.removeAll { $0.id == i.id }; c.macroShortcuts[i.id] = nil
        case .clear: ws.clearGroups.items.removeAll { $0.id.uuidString == i.id }; c.clearShortcuts[i.id] = nil; c.clearColors[i.id] = nil
        }
        settings.config = c
        engine.update()
    }
    func name(_ i: Router.Item) -> String {
        switch i.section {
        case .timers: ws.timers.items.first { $0.id.uuidString == i.id }?.name ?? ""; case .messages: ws.messages.items.first { $0.id.uuidString == i.id }?.name ?? ""; case .props: ws.props.items.first { $0.id.uuidString == i.id }?.name ?? ""
        case .macros: ws.macros.items.first { $0.id == i.id }?.name ?? ""; case .clear: ws.clearGroups.items.first { $0.id.uuidString == i.id }?.name ?? ""
        }
    }
    /// How many macros would lose a step.
    func uses(_ i: Router.Item) -> Int {
        ws.macros.items.filter { m in !(i.section == .macros && m.id == i.id) && m.commands.contains { c in
            switch (i.section, c) {
            case (.timers, .timer(let id, _)), (.messages, .message(let id, _)), (.messages, .hideMessage(let id)), (.props, .prop(let id, _)), (.clear, .clearGroup(let id)): id.uuidString == i.id
            case (.macros, .macro(let id, let n)): MacroLookup.find(id: id, name: n, in: ws.macros.items)?.id == i.id
            default: false
            }
        } }.count
    }
    func openInEditor(_ p: PropSpec, _ open: (String, ProSlide, @escaping (ProSlide) -> Void) -> Void) {
        open(p.name, PropArt.slide(p.slide)) { [ws = context.workspace] s in if let i = ws.props.items.firstIndex(where: { $0.id == p.id }) { ws.props.items[i].slide = s.raw.encoded() } }
    }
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
            Text([item?.section == .macros ? "Slides that use it will do nothing." : nil, n > 0 ? "\(n) macro\(n == 1 ? " uses" : "s use") it and will skip that step." : nil, "This cannot be undone."].compactMap { $0 }.joined(separator: " "))
        }.sheet(isPresented: Binding(get: { router.isCopyingSlide && active == .key }, set: { router.isCopyingSlide = $0 })) { SlideCopySheet(tools: tools) }
    }
}

struct LiveToolsWindow: View {
    let tools: LiveTools
    @ObservedObject var router: Router
    @ObservedObject private var settings: LiveToolsSettings
    @ObservedObject private var timers: Store<TimerSpec>
    @ObservedObject private var messages: Store<MessageSpec>
    @ObservedObject private var props: Store<PropSpec>
    @ObservedObject private var macros: Store<MacroSpec>
    @ObservedObject private var clear: Store<ClearGroupSpec>
    init(_ t: LiveTools) { tools = t; router = t.router; settings = t.settings; let w = t.context.workspace; timers = w.timers; messages = w.messages; props = w.props; macros = w.macros; clear = w.clearGroups }
    private struct Row: Identifiable { var id: String, name: String, detail: String, symbol: String, color: Color, collection: String }
    private var rows: [Row] {
        switch router.section {
        case .timers: timers.items.map { Row(id: $0.id.uuidString, name: $0.name, detail: $0.summary, symbol: "timer", color: DS.ink3, collection: "") }
        case .messages: messages.items.map { Row(id: $0.id.uuidString, name: $0.name, detail: Template.shown($0.template, timers.items), symbol: "text.bubble", color: DS.ink3, collection: "") }
        case .props: props.items.map { Row(id: $0.id.uuidString, name: $0.name, detail: "", symbol: "seal", color: DS.ink3, collection: $0.collection) }
        case .macros: macros.items.map { Row(id: $0.id, name: $0.name, detail: "", symbol: Symbols.exists($0.symbol) ? $0.symbol : "bolt", color: $0.color.ui, collection: $0.collection) }
        case .clear: clear.items.map { Row(id: $0.id.uuidString, name: $0.name, detail: $0.summary, symbol: Symbols.exists($0.symbol) ? $0.symbol : "xmark.circle", color: settings.config.clearColors[$0.id.uuidString]?.ui ?? DS.ink3, collection: "") }
        }
    }
    private var collections: [String] { switch router.section { case .props: Collections.names(props.items.map(\.collection), order: settings.config.propCollections); case .macros: Collections.names(macros.items.map(\.collection), order: settings.config.macroCollections); default: [""] } }
    var body: some View {
        let list = rows, current = list.first { $0.id == router.selection[router.section] } ?? list.first
        VStack(spacing: 0) {
            HStack { Spacer(); Segments($router.section, Router.Section.allCases.map { .init($0, $0.title, symbol: $0.symbol) }); Spacer() }.padding(DS.Space.m)
            Hairline()
            HStack(spacing: 0) {
                VStack(spacing: 0) {
                    ScrollView { LazyVStack(alignment: .leading, spacing: 2) { ForEach(collections, id: \.self) { c in
                        if collections.count > 1 { header(c) }
                        ForEach(list.filter { $0.collection == c || collections.count == 1 }) { row($0, current?.id == $0.id) }
                    } }.padding(DS.Space.s) }
                    Hairline(); bar(current?.id)
                }.frame(width: 220)
                Hairline(vertical: true)
                Group {
                    if let current { editor(current.id).id("\(router.section)/\(current.id)") }
                    else { EmptyState(router.section.symbol, "No \(router.section.title.lowercased()) yet", hint: "Add the first one.") { if router.section == .props { Button("Add text") { NewPropMenu(tools: tools).text() }.buttonStyle(.ds(.primary)); Button("Add picture…") { NewPropMenu(tools: tools).picture() }.buttonStyle(.ds(.outline)) } else { Button("Add \(router.section.one)", action: add).buttonStyle(.ds(.primary)) } } }
                }.frame(maxWidth: .infinity, maxHeight: .infinity)
            }
        }.modifier(Questions(tools: tools, router: router))
    }
    private func header(_ c: String) -> some View {
        HStack { SectionLabel(c); IconMenu("ellipsis", "Collection \(c)") { Button("Rename…") { renaming = c; newName = c }; Button("Move up") { shift(c) }.disabled(collections.first == c) } }.padding(.leading, DS.Space.m).padding(.top, DS.Space.m)
            .dropDestination(for: String.self) { s, _ in guard let id = s.first.flatMap({ $0.split(separator: "|", maxSplits: 1).last }).map(String.init) else { return false }; put(id, into: c); return true }
            .alert("Rename collection", isPresented: Binding(get: { renaming == c }, set: { if !$0 { renaming = nil } })) {
                TextField("Name", text: $newName); Button("Cancel", role: .cancel) {}; Button("Rename") { rename(c, newName.trimmingCharacters(in: .whitespacesAndNewlines)) }
            }
    }
    @State private var renaming: String?
    @State private var newName = ""
    private func rename(_ c: String, _ n: String) {
        guard !n.isEmpty, n != c else { return }
        func swap(_ order: [String]) -> [String] { var seen: Set<String> = []; return order.map { $0 == c ? n : $0 }.filter { seen.insert($0).inserted } }
        if router.section == .props { settings.config.propCollections = swap(collections); props.items = props.items.map { var p = $0; if p.collection == c { p.collection = n }; return p } }
        if router.section == .macros { settings.config.macroCollections = swap(collections); macros.items = macros.items.map { var m = $0; if m.collection == c { m.collection = n }; return m } }
    }
    private func shift(_ c: String) {
        var o = collections; guard let i = o.firstIndex(of: c), i > 0 else { return }
        o.swapAt(i, i - 1)
        if router.section == .props { settings.config.propCollections = o } else { settings.config.macroCollections = o }
    }
    private func put(_ id: String, into c: String) {
        if router.section == .props, let i = props.items.firstIndex(where: { $0.id.uuidString == id }) { props.items[i].collection = c }
        if router.section == .macros, let i = macros.items.firstIndex(where: { $0.id == id }) { macros.items[i].collection = c }
    }
    private func row(_ r: Row, _ on: Bool) -> some View {
        let s = router.section
        return Button { router.selection[s] = r.id } label: {
            HStack(spacing: DS.Space.m) {
                Image(systemName: r.symbol).foregroundStyle(r.color).frame(width: 18)
                VStack(alignment: .leading, spacing: 1) { Text(r.name.isEmpty ? "Untitled" : r.name).lineLimit(1); if !r.detail.isEmpty { Text(r.detail).font(DS.caption).foregroundStyle(DS.ink3).lineLimit(1) } }
            }.padding(.vertical, r.detail.isEmpty ? 0 : DS.Space.xs).dsRow(selected: on)
        }.buttonStyle(.plain).reorderable("edit-\(s.rawValue)", r.id) { move($0, before: r) }
            .contextMenu {
                Button("Move up") { step(r, -1) }.disabled(neighbour(r, -1) == nil); Button("Move down") { step(r, 1) }.disabled(neighbour(r, 1) == nil); Divider()
                Button("Duplicate") { tools.duplicate(s, r.id) }; Button("Delete…") { router.deleting = .init(section: s, id: r.id) }
            }
    }
    private func neighbour(_ r: Row, _ d: Int) -> Row? {
        let list = rows.filter { $0.collection == r.collection }
        guard let i = list.firstIndex(where: { $0.id == r.id }), list.indices.contains(i + d) else { return nil }
        return list[i + d]
    }
    private func step(_ r: Row, _ d: Int) { if let n = neighbour(r, d) { if d < 0 { move(r.id, before: n) } else { move(n.id, before: r) } } }
    private func move(_ id: String, before r: Row) {
        let u = UUID(uuidString: id), v = UUID(uuidString: r.id)
        if collections.count > 1 { put(id, into: r.collection) }
        switch router.section {
        case .timers: if let u, let v { timers.move(u, before: v) }; case .messages: if let u, let v { messages.move(u, before: v) }; case .props: if let u, let v { props.move(u, before: v) }
        case .macros: macros.move(id, before: r.id); case .clear: if let u, let v { clear.move(u, before: v) }
        }
    }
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
        case .timers: router.selection[s] = tools.addTimer().uuidString; case .messages: router.selection[s] = tools.addMessage().uuidString; case .props: break
        case .macros: router.selection[s] = tools.addMacro(); case .clear: router.selection[s] = tools.addClearGroup().uuidString
        }
    }
    @ViewBuilder private func editor(_ id: String) -> some View {
        let c = tools.context
        switch router.section {
        case .timers: if let t = timers.items.first(where: { $0.id.uuidString == id }) { ScrollView { TimerEditor(tools: tools, settings: settings, live: c.live, engine: tools.engine, spec: timers.binding(t)) } }
        case .messages: if let m = messages.items.first(where: { $0.id.uuidString == id }) { ScrollView { MessageEditor(tools: tools, settings: settings, timers: timers, live: c.live, spec: messages.binding(m)) } }
        case .props: if let p = props.items.first(where: { $0.id.uuidString == id }) { PropEditor(tools: tools, settings: settings, timers: timers, live: c.live, spec: props.binding(p), collections: collections) }
        case .macros: if let m = macros.items.first(where: { $0.id == id }) { ScrollView { MacroEditor(tools: tools, settings: settings, spec: macros.binding(m), collections: collections) } }
        case .clear: if let g = clear.items.first(where: { $0.id.uuidString == id }) { ScrollView { ClearGroupEditor(tools: tools, settings: settings, spec: clear.binding(g)) } }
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
            TimerStyleFields(style: d.timerStyle, overruns: settings.config.defaults.timerOverrun)
            SectionLabel("New messages").padding(.top, DS.Space.xl)
            Field("Look") { ThemeChoice(context: tools.context, none: "Bar at the bottom", theme: d.messageTheme).frame(width: 260) }
            OptionalLength("Hide by themselves", d.messageAutoClear)
            Toggle("Start their timers when shown", isOn: d.messageStartsTimers).toggleStyle(.ds)
            SectionLabel("New props").padding(.top, DS.Space.xl)
            Field("Transition") { TransitionFields(transition: d.propTransition).frame(width: 260) }
            OptionalLength("Hide by themselves", d.propAutoClear)
            SectionLabel("All props").padding(.top, DS.Space.xl)
            Toggle("Show one prop at a time", isOn: $settings.config.onePropAtATime).toggleStyle(.ds)
            SectionLabel("Stage message").padding(.top, DS.Space.xl)
            Toggle("Flash when shown", isOn: d.stageFlashes).toggleStyle(.ds)
            OptionalLength("Clear by itself", d.stageAutoClear, suggested: 30)
            Field("Messages used before") { Button("Forget them") { settings.config.stageNotes.removeAll { !$0.isPinned } }.buttonStyle(.ds(.outline)).disabled(!settings.config.stageNotes.contains { !$0.isPinned }).help("Pinned ones stay") }
        }
    }
}
