import SwiftUI
import Core
import Render
import ProFormat

extension ClearGroupSpec {
    var summary: String {
        let on = OutputLayer.clearable.filter(layers.contains)
        return on.count == OutputLayer.clearable.count ? "Everything" : on.isEmpty ? "No layers yet" : on.map(\.title).joined(separator: ", ")
    }
}
struct ClearPanel: View {
    let tools: LiveTools
    @ObservedObject private var store: Store<ClearGroupSpec>
    @StateObject private var active: Part<Set<OutputLayer>>
    @ObservedObject private var settings: LiveToolsSettings
    init(_ t: LiveTools) { tools = t; store = t.context.workspace.clearGroups; settings = t.settings; _active = StateObject(wrappedValue: Part(t.context.live) { l in Set(OutputLayer.allCases.filter(l.isActive)) }) }
    var body: some View {
        VStack(spacing: 0) {
            PanelHeader("Clear groups") { IconButton("plus", "Add clear group") { tools.router.edit(.clear, tools.addClearGroup().uuidString) } }
            if store.items.isEmpty { EmptyState("xmark.circle", "No clear groups", hint: "One button that takes chosen layers off air.") { Button("Add clear group") { tools.router.edit(.clear, tools.addClearGroup().uuidString) }.buttonStyle(.ds(.primary)) } }
            else { ScrollView { LazyVStack(spacing: DS.Space.m) { ForEach(store.items) { g in row(g).reorderable("clear", g.id.uuidString) { id in UUID(uuidString: id).map { store.move($0, before: g.id) } } } }.padding(DS.Space.m) } }
        }
    }
    private func row(_ g: ClearGroupSpec) -> some View {
        let active = g.layers.contains(where: active.value.contains)
        return Button { tools.context.commands.run(.clearGroup(g.id)) } label: {
            HStack(spacing: DS.Space.l) {
                Image(systemName: Symbols.exists(g.symbol) ? g.symbol : "xmark.circle.fill").font(DS.text(18)).foregroundStyle(settings.config.clearColors[g.id.uuidString]?.ui ?? DS.ink).frame(width: 24)
                VStack(alignment: .leading, spacing: 2) { Text(g.name).font(DS.strong).foregroundStyle(DS.ink).lineLimit(1); Text(g.summary).font(DS.caption).foregroundStyle(DS.ink3).lineLimit(1) }
                Spacer(minLength: 0)
                if let k = settings.config.clearShortcuts[g.id.uuidString] { Text(k.title).font(DS.caption).foregroundStyle(DS.ink3) }
            }.opacity(active ? 1 : 0.55).padding(.horizontal, DS.Space.l).frame(minHeight: 48).dsCard().contentShape(.rect)
        }.buttonStyle(.plain).help("Clear \(g.summary.lowercased())").accessibilityLabel("Clear \(g.name)").accessibilityValue(active ? "On air" : "Nothing to clear")
            .contextMenu { Button("Edit…") { tools.router.edit(.clear, g.id.uuidString) }; Button("Duplicate") { tools.duplicate(.clear, g.id.uuidString) }; Divider(); Button("Delete…") { tools.router.deleting = .init(section: .clear, id: g.id.uuidString) } }
    }
}
struct ClearGroupEditor: View {
    let tools: LiveTools
    @ObservedObject var settings: LiveToolsSettings
    @Binding var spec: ClearGroupSpec
    var body: some View {
        let key = spec.id.uuidString
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Field("Name") { TextField("Name", text: $spec.name).dsField().frame(width: 260) }
            Field("Symbol and colour") { HStack(spacing: DS.Space.m) { SymbolField(symbol: $spec.symbol, color: settings.config.clearColors[key]?.ui ?? DS.ink); ColorDot("Colour", Binding(get: { settings.config.clearColors[key] ?? .white }, set: { settings.config.clearColors[key] = $0 })) } }
            Field("Shortcut") { ShortcutField(tools: tools, entry: "clear/\(key)", shortcut: Binding(get: { settings.config.clearShortcuts[key] }, set: { settings.config.clearShortcuts[key] = $0 })) }
            SectionLabel("Clears").padding(.top, DS.Space.l)
            ForEach(OutputLayer.clearable, id: \.self) { l in Toggle(l.title, isOn: Binding(get: { spec.layers.contains(l) }, set: { if $0 { spec.layers.insert(l) } else { spec.layers.remove(l) } })).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
            if !spec.layers.isDisjoint(with: [.slide, .announcements]) { Hairline(); Toggle("Stop the timeline too", isOn: $spec.stopsTimelines).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
        }.editorPage()
    }
}

struct StageMessagePanel: View {
    let tools: LiveTools
    @ObservedObject private var engine: LiveEngine
    @ObservedObject private var settings: LiveToolsSettings
    @ObservedObject private var layouts: Store<StageLayoutSpec>
    @State private var text = ""
    @FocusState private var typing: Bool
    init(_ t: LiveTools) { tools = t; engine = t.engine; settings = t.settings; layouts = t.context.workspace.stageLayouts }
    var body: some View {
        let blank = text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty, notes = settings.config.stageNotes.sorted { $0.isPinned && !$1.isPinned }
        VStack(spacing: 0) {
            PanelHeader("Stage message")
            VStack(alignment: .leading, spacing: DS.Space.m) {
                TextField("To the people on stage", text: $text, axis: .vertical).lineLimit(2...4).focused($typing).padding(.vertical, DS.Space.m).dsField().onSubmit(show).accessibilityLabel("Stage message")
                HStack(spacing: DS.Space.s) {
                    Button("Show", action: show).buttonStyle(.ds(.primary)).disabled(blank)
                    Button("Flash") { blank || text == engine.stage ? engine.flashStage() : engine.showStage(text, flash: true) }.buttonStyle(.ds(.outline)).disabled(blank && engine.stage.isEmpty).help("Blink three times to catch the eye")
                    Spacer(minLength: 0)
                    Button("Clear") { tools.context.commands.run(.stageMessage("")) }.buttonStyle(.ds()).disabled(engine.stage.isEmpty)
                }
                if !engine.stage.isEmpty { VStack(alignment: .leading, spacing: DS.Space.xs) { Text("On stage").font(DS.caption).foregroundStyle(DS.live); Text(engine.stage).font(DS.title).fixedSize(horizontal: false, vertical: true) }.padding(DS.Space.l).frame(maxWidth: .infinity, alignment: .leading).dsCard(live: true) }
                if !layouts.items.contains(where: { $0.boxes.contains { $0.content == .stageMessage } }) { Label("No stage layout has a place for messages yet", systemImage: "info.circle").font(DS.small).foregroundStyle(DS.ink3) }
            }.padding(.horizontal, DS.Space.l).padding(.bottom, DS.Space.l)
            if !notes.isEmpty {
                SectionLabel("Used before").padding(.horizontal, DS.Space.l)
                ScrollView { LazyVStack(spacing: 2) { ForEach(notes) { NoteRow(tools: tools, note: $0, isShown: $0.text == engine.stage, reuse: { text = $0 }) } }.padding(DS.Space.s) }
            } else { Spacer(minLength: 0) }
        }
    }
    private func show() { guard !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { return }; tools.context.commands.run(.stageMessage(text)); text = "" }
}
private struct NoteRow: View {
    let tools: LiveTools, note: StageNote, isShown: Bool, reuse: (String) -> Void
    var body: some View {
        HStack(spacing: DS.Space.xs) {
            Button { tools.context.commands.run(.stageMessage(note.text)) } label: { Text(note.text).lineLimit(2).frame(maxWidth: .infinity, alignment: .leading).contentShape(.rect) }.buttonStyle(.plain).help("Show “\(note.text)”")
            IconButton(note.isPinned ? "pin.fill" : "pin", note.isPinned ? "Unpin" : "Keep at the top") { change { $0.isPinned.toggle() } }
        }.dsRow(selected: isShown).contextMenu { Button("Copy to the field") { reuse(note.text) }; Button("Remove") { tools.settings.config.stageNotes.removeAll { $0.text == note.text } } }
    }
    private func change(_ f: (inout StageNote) -> Void) { if let i = tools.settings.config.stageNotes.firstIndex(where: { $0.text == note.text }) { f(&tools.settings.config.stageNotes[i]) } }
}
