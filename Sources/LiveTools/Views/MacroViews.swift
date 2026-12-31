import SwiftUI
import AppKit
import UniformTypeIdentifiers
import Core
import Render
import ProFormat

struct MacrosPanel: View {
    let tools: LiveTools
    @ObservedObject private var store: Store<MacroSpec>
    @ObservedObject private var settings: LiveToolsSettings
    @ObservedObject private var runner: MacroRunner
    @State private var collection: String?
    @State private var search = ""
    @State private var flash: String?
    init(_ t: LiveTools) { tools = t; store = t.context.workspace.macros; settings = t.settings; runner = t.macros }
    var body: some View {
        let names = tools.collections(.macros), wanted = SearchText(search)
        let list = store.items.filter { (collection == nil || $0.collection == collection) && wanted.matches($0.name) }, ids = list.map(\.key)
        VStack(spacing: 0) {
            PanelHeader("Macros") {
                IconButton(settings.config.macrosAsList ? "square.grid.2x2" : "list.bullet", settings.config.macrosAsList ? "Show as tiles" : "Show as list") { settings.config.macrosAsList.toggle() }
                IconButton("plus", "Add macro") { tools.router.edit(.macros, tools.addMacro(collection: collection)) }
            }
            if store.items.isEmpty { EmptyState("bolt", "No macros yet", hint: "One click for several things: lights, look, timer. Slides can run them too.") { Button("Add macro") { tools.router.edit(.macros, tools.addMacro()) }.buttonStyle(.ds(.primary)) } }
            else {
                if names.count > 1 || store.items.count > 12 {
                    HStack(spacing: DS.Space.s) {
                        if names.count > 1 { CollectionFilter(collection: $collection, names: names) }
                        if store.items.count > 12 || !search.isEmpty { SearchField("Search macros", text: $search, submit: { if let m = list.first { run(m) } }) }
                    }.padding(.horizontal, DS.Space.m)
                }
                if list.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: search.isEmpty ? "This collection is empty." : "No macro here contains “\(search)”.") } else {
                    ScrollView {
                        if settings.config.macrosAsList { LazyVStack(spacing: 2) { ForEach(list) { row($0, ids) } }.padding(DS.Space.s) }
                        else { LazyVGrid(columns: [GridItem(.adaptive(minimum: 90), spacing: DS.Space.m)], spacing: DS.Space.m) { ForEach(list) { tile($0, ids) } }.padding(DS.Space.m) }
                    }
                }
            }
        }.onChange(of: runner.lastRun?.stamp) {
            let id = runner.lastRun?.id; flash = id
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.6) { if flash == id { flash = nil } }
        }
    }
    private func run(_ m: MacroSpec) { tools.context.commands.run(.macro(id: m.id, name: m.name)) }
    private func tile(_ m: MacroSpec, _ ids: [String]) -> some View {
        button(m, ids, sideways: true, gap: DS.Space.m) {
            VStack(spacing: DS.Space.s) {
                Image(systemName: Symbols.exists(m.symbol) ? m.symbol : "bolt").font(DS.text(18)).foregroundStyle(m.color.ui).frame(height: 24)
                Text(m.name).font(DS.small).foregroundStyle(DS.ink).lineLimit(2).multilineTextAlignment(.center).frame(minHeight: 30)
            }.padding(DS.Space.m).frame(maxWidth: .infinity).dsCard(selected: flash == m.id)
        }
    }
    private func row(_ m: MacroSpec, _ ids: [String]) -> some View {
        button(m, ids, sideways: false, gap: 2) {
            HStack(spacing: DS.Space.m) {
                Image(systemName: Symbols.exists(m.symbol) ? m.symbol : "bolt").foregroundStyle(m.color.ui).frame(width: 20)
                Text(m.name).lineLimit(1); Spacer(minLength: DS.Space.s)
                if let k = settings.config.macroShortcuts[m.id] { Text(k.title).font(DS.caption).foregroundStyle(DS.ink3) }
            }.dsRow(selected: flash == m.id)
        }
    }
    private func button<L: View>(_ m: MacroSpec, _ ids: [String], sideways: Bool, gap: Double, @ViewBuilder label: () -> L) -> some View {
        Button { run(m) } label: { label() }.buttonStyle(.plain)
            .help(settings.config.macroShortcuts[m.id].map { "Run \(m.name) (\($0.title))" } ?? "Run \(m.name)").accessibilityLabel("Run \(m.name)")
            .contextMenu {
                Button("Edit…") { tools.router.edit(.macros, m.id) }; Button("Duplicate") { tools.duplicate(.macros, m.id) }
                Divider(); Button("Delete…") { tools.router.deleting = .init(section: .macros, id: m.id) }
            }.reorderable(Router.Section.macros.kind, m.key, among: ids, sideways: sideways, gap: gap) { tools.move(.macros, $0, before: $1) }
    }
}

struct MacroEditor: View {
    let tools: LiveTools
    @ObservedObject var settings: LiveToolsSettings
    @Binding var spec: MacroSpec
    let collections: [String]
    private struct Step: Identifiable, Equatable { let id = UUID(); var command: Command }
    @State private var steps: [Step] = []
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            HStack(spacing: DS.Space.m) {
                NameField("Name", spec.name) { spec.name = $0 }.id(spec.id)
                Button { tools.context.commands.run(.macro(id: spec.id, name: spec.name)) } label: { Label("Run", systemImage: "play.fill") }.buttonStyle(.ds(.outline)).disabled(steps.isEmpty)
            }
            Field("Collection") { CollectionChoice(collection: $spec.collection, known: collections).frame(width: 200) }
            Field("Symbol and colour") { HStack(spacing: DS.Space.m) { SymbolField(symbol: $spec.symbol, color: spec.color.ui); ColorDot("Colour", $spec.color) } }
            Field("Shortcut") { ShortcutField(Binding(get: { settings.config.macroShortcuts[spec.id] }, set: { settings.edit("Change shortcut", \.macroShortcuts[spec.id], to: $0) })) { tools.shortcuts.owner(of: $0, except: "macro/\(spec.id)") } }
            HStack { SectionLabel("Steps, from top to bottom"); add }.padding(.top, DS.Space.l)
            if steps.isEmpty { Text("Add what this macro should do. Slides that use it run it too.").font(DS.small).foregroundStyle(DS.ink3) }
            if MacroLookup.loops(spec.id, in: tools.context.workspace.macros.items) { Label("This macro leads back to itself. The repeat is skipped.", systemImage: "arrow.triangle.2.circlepath").font(DS.small).foregroundStyle(DS.warn) }
            ForEach(Array(steps.enumerated()), id: \.element.id) { i, s in
                if i > 0 { Hairline() }
                StepRow(tools: tools, number: i + 1, macro: spec.id, command: Binding(get: { steps.first { $0.id == s.id }?.command ?? s.command }, set: { n in write { l in if let j = l.firstIndex(where: { $0.id == s.id }) { l[j].command = n } } })) {
                    Button("Run this step") { tools.context.commands.run(s.command) }
                    Divider(); Button("Move up") { change { $0.swapAt(i, i - 1) } }.disabled(i == 0); Button("Move down") { change { $0.swapAt(i, i + 1) } }.disabled(i == steps.count - 1)
                    Button("Duplicate") { change { $0.insert(Step(command: s.command), at: i + 1) } }; Divider(); Button("Remove") { change { $0.removeAll { $0.id == s.id } } }
                }.reorderable("step", s.id.uuidString, among: steps.map(\.id.uuidString), gap: DS.Space.m) { id, next in
                    change { l in
                        guard id != next, let from = l.firstIndex(where: { $0.id.uuidString == id }) else { return }
                        let x = l.remove(at: from); l.insert(x, at: next.flatMap { n in l.firstIndex { $0.id.uuidString == n } } ?? l.count)
                    }
                }
            }
        }.editorPage()
            .onAppear(perform: load).onChange(of: spec.commands) { if spec.commands != steps.map(\.command) { load() } }
    }
    /// What is typed or chosen in a step goes on as one change. Adding, moving and removing are steps of undo of their own.
    private func write(_ f: (inout [Step]) -> Void) { var l = steps; f(&l); guard l != steps else { return }; steps = l; spec.commands = l.map(\.command) }
    private func change(_ f: (inout [Step]) -> Void) { tools.context.undo.step { write(f) } }
    private func load() { steps = spec.commands.map { Step(command: $0) } }
    private var add: some View {
        Menu {
            ForEach(CommandKind.groups, id: \.title) { g in Section(g.title) { ForEach(g.kinds) { k in
                let c = k == .macro ? tools.context.workspace.macros.items.first { $0.id != spec.id }.map { Command.macro(id: $0.id, name: $0.name) } : k.make(tools.context)
                Button { if let c { change { $0.append(Step(command: c)) } } } label: { Label(c == nil ? "\(k.title) (\(k.missing.lowercased()))" : k.title, systemImage: k.symbol) }.disabled(c == nil)
            } } }
        } label: { Label("Add step", systemImage: "plus").font(DS.strong).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).contentShape(.rect) }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize()
    }
}

struct StepRow<MenuItems: View>: View {
    let tools: LiveTools, number: Int, macro: String
    @Binding var command: Command
    @ViewBuilder let menu: () -> MenuItems
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            HStack(spacing: DS.Space.m) {
                Text("\(number)").font(DS.caption).monospacedDigit().foregroundStyle(DS.ink3).frame(width: 16)
                Image(systemName: command.kind.symbol).foregroundStyle(DS.ink2).frame(width: 20)
                Text(command.kind.title).font(DS.body).fixedSize()
                Spacer(minLength: DS.Space.s)
                CommandFields(tools: tools, macro: macro, command: $command).frame(maxWidth: 300, alignment: .trailing)
                IconMenu("ellipsis", "Step \(number) options", items: menu)
            }
            CommandExtras(tools: tools, command: $command).padding(.leading, 52)
            if let why = command.problem(tools.context) { Label("This step will be skipped: \(why)", systemImage: "exclamationmark.triangle").font(DS.small).foregroundStyle(DS.warn).padding(.leading, 52) }
        }.padding(.vertical, DS.Space.xs).contentShape(.rect).accessibilityElement(children: .contain).accessibilityLabel("Step \(number), \(command.summary(tools.context))")
    }
}

/// The choices that belong to one command.
struct CommandFields: View {
    let tools: LiveTools, macro: String
    @Binding var command: Command
    private var ws: Workspace { tools.context.workspace }
    var body: some View {
        switch command {
        case .clearAll, .nextSlide, .previousSlide: EmptyView()
        case .clear(let l): Choice("Layer", current: l.title) { ForEach(OutputLayer.clearable, id: \.self) { x in Tick(x.title, x == l) { command = .clear(x) } } }
        case .clearGroup(let id): pick("Clear group", ws.clearGroups.items.map { ($0.id, $0.name) }, id) { .clearGroup($0) }
        case .look(let id): pick("Look", ws.looks.items.map { ($0.id, $0.name) }, id) { .look($0) }
        case .stageLayout(let s, let l): HStack(spacing: DS.Space.s) {
            pick("Stage layout", ws.stageLayouts.items.map { ($0.id, $0.name) }, l) { .stageLayout(screen: s, layout: $0) }; Text("on").foregroundStyle(DS.ink3)
            pick("Stage screen", ws.screens.items.filter(\.isStage).map { ($0.id, $0.name) }, s) { .stageLayout(screen: $0, layout: l) } }
        case .macro(let id, let n):
            Choice("Macro", current: MacroLookup.find(id: id, name: n, in: ws.macros.items)?.name ?? (n.isEmpty ? nil : "\(n) (missing)")) { ForEach(ws.macros.items.filter { $0.id != macro }) { m in Tick(m.name, m.id == id) { command = .macro(id: m.id, name: m.name) } } }
        case .timer(let id, let t): HStack(spacing: DS.Space.s) {
            pick("Timer", ws.timers.items.map { ($0.id, $0.name) }, id) { .timer($0, t) }
            Segments(Binding(get: { t }, set: { command = .timer(id, $0) }), [.init(.start, "Start", symbol: "play.fill"), .init(.stop, "Stop", symbol: "pause.fill"), .init(.reset, "Reset", symbol: "arrow.counterclockwise")], iconsOnly: true).fixedSize() }
        case .showTimer(let id, let on): HStack(spacing: DS.Space.s) { pick("Timer", ws.timers.items.map { ($0.id, $0.name) }, id) { .showTimer($0, on: on) }; onOff("Show", "Hide", on) { .showTimer(id, on: $0) } }
        case .adjustTimer(let id, let by): HStack(spacing: DS.Space.s) { pick("Timer", ws.timers.items.map { ($0.id, $0.name) }, id) { .adjustTimer($0, by: by) }; NumberField("Seconds to add", Binding(get: { by }, set: { command = .adjustTimer(id, by: $0) }), digits: 1, width: 64); Text("s").foregroundStyle(DS.ink3) }
        case .prop(let id, let on): HStack(spacing: DS.Space.s) { pick("Prop", ws.props.items.map { ($0.id, $0.name) }, id) { .prop($0, on: on) }; onOff("Show", "Hide", on) { .prop(id, on: $0) } }
        case .media(let m): MediaChoice(tools: tools, audio: false, item: m) { command = .media($0) }
        case .audio(let m): MediaChoice(tools: tools, audio: true, item: m) { command = .audio($0) }
        case .playlist(let id, let how): HStack(spacing: DS.Space.s) {
            pick("Playlist", DJPlaylists.list(tools.context).map { ($0.id, $0.name) }, id) { .playlist($0, how) }
            Segments(Binding(get: { how }, set: { command = .playlist(id, $0) }), [.init(.play, "Play"), .init(.press, "Play or stop")]).fixedSize() }
        case .videoInput(let id): pick("Video input", VideoInputs.list(tools.context).map { ($0.id, $0.name) }, id) { .videoInput($0) }
        case .slide(let p, let cue): PresentationChoice(tools: tools, path: p) { new in command = .slide(presentation: new, cue: new == p ? cue : (try? tools.context.documents.document(URL(fileURLWithPath: new)))?.sequence().first?.cue.id ?? "") }
        case .timeline(let p, let on): HStack(spacing: DS.Space.s) { PresentationChoice(tools: tools, path: p) { command = .timeline(presentation: $0, play: on) }; onOff("Play", "Stop", on) { .timeline(presentation: p, play: $0) } }
        case .record(let on): onOff("Start", "Stop", on) { .record($0) }
        case .midi(let b): Choice("MIDI message", current: MidiMessage(b)?.kind.title ?? "Bytes") {
            ForEach(MidiMessage.Kind.allCases, id: \.self) { k in Tick(k.title, MidiMessage(b)?.kind == k) { let m = MidiMessage(b); command = .midi(MidiMessage(k, channel: m?.channel ?? 1, first: m?.first ?? 60, second: m?.second ?? 100).bytes) } }
            Tick("Bytes", MidiMessage(b) == nil) { command = .midi([0xF0, 0xF7]) } }
        case .message, .hideMessage, .stageMessage: EmptyView()
        }
    }
    private func pick(_ label: String, _ list: [(id: UUID, name: String)], _ current: UUID, _ make: @escaping (UUID) -> Command) -> some View {
        Choice(label, current: list.first { $0.id == current }?.name) { ForEach(list, id: \.id) { x in Tick(x.name, x.id == current) { command = make(x.id) } } }
    }
    private func onOff(_ a: String, _ b: String, _ on: Bool, _ make: @escaping (Bool) -> Command) -> some View { Segments(Binding(get: { on }, set: { command = make($0) }), [.init(true, a), .init(false, b)]).fixedSize() }
}
/// A second line for commands that need one.
struct CommandExtras: View {
    let tools: LiveTools
    @Binding var command: Command
    var body: some View {
        switch command {
        case .slide(let p, let cue) where !p.isEmpty: SlideChoice(tools: tools, path: p, cue: cue) { command = .slide(presentation: p, cue: $0) }
        case .midi(let b):
            if let m = MidiMessage(b) {
                HStack(spacing: DS.Space.s) {
                    midi("Channel", m.channel, 1...16) { var n = m; n.channel = $0; return n }; midi(m.kind.first, m.first, 0...127) { var n = m; n.first = $0; return n }
                    if m.kind == .noteOn || m.kind == .noteOff { Text(MidiMessage.noteName(m.first)).font(DS.small).foregroundStyle(DS.ink3) }
                    if let s = m.kind.second { midi(s, m.second, 0...127) { var n = m; n.second = $0; return n } }
                    Spacer(minLength: 0)
                }
            } else { ValueField("Bytes", Binding(get: { b }, set: { command = .midi($0) }), prompt: "F0 7E 7F F7", text: MidiMessage.hex, parse: MidiMessage.bytes(hex:)) }
        default: EmptyView()
        }
    }
    private func midi(_ t: String, _ v: Int, _ r: ClosedRange<Double>, _ make: @escaping (Int) -> MidiMessage) -> some View {
        HStack(spacing: DS.Space.xs) { Text(t).font(DS.small).foregroundStyle(DS.ink3).fixedSize(); NumberField(t, Binding(get: { Double(v) }, set: { command = .midi(make(Int($0)).bytes) }), in: r, digits: 1, width: 56) }
    }
}

struct MediaChoice: View {
    let tools: LiveTools, audio: Bool, item: MediaItem, pick: (MediaItem) -> Void
    var body: some View {
        let bins = tools.context.workspace.media.items.filter { $0.isAudio == audio }.map { ($0.id, $0.name, $0.items.filter { $0.kind != .input }) }.filter { !$0.2.isEmpty }
        Choice(audio ? "Audio" : "Media", current: item.path.isEmpty ? nil : item.name) {
            ForEach(bins, id: \.0) { b in Menu(b.1) { ForEach(b.2) { m in Tick(m.name, m.path == item.path) { pick(m) } } } }
            if !bins.isEmpty { Divider() }
            Button("Choose a file…") {
                if let u = MediaItem.choose(audio ? [.audio] : [.image, .video], prompt: "Choose").first, let m = tools.context.mediaItem(adding: u) { pick(m) }
            }
        }
    }
}
/// Finds a presentation by typing part of its name: libraries can hold hundreds.
struct PresentationChoice: View {
    let tools: LiveTools, path: String, pick: (String) -> Void
    @State private var open = false
    var body: some View {
        Button { open = true } label: { ChoiceFace(path.isEmpty ? "Choose…" : URL(fileURLWithPath: path).deletingPathExtension().lastPathComponent, isEmpty: path.isEmpty) }
            .buttonStyle(.plain).accessibilityLabel("Presentation").popover(isPresented: $open, arrowEdge: .bottom) { PresentationList(tools: tools, current: path) { pick($0); open = false } }
    }
}
struct PresentationList: View {
    let tools: LiveTools, current: String, pick: (String) -> Void
    @State private var search = ""
    @State private var cursor = ListCursor<URL>()
    /// Until something is typed or an arrow is pressed, the list shows the presentation that is chosen now.
    @State private var isLooking = false
    @State private var all: [(library: String, url: URL)] = []
    var body: some View {
        let wanted = SearchText(search), hits = wanted.isEmpty ? all : all.filter { wanted.matches($0.url.deletingPathExtension().lastPathComponent) }, rows = hits.map(\.url), aim = isLooking ? cursor.row(in: rows) : nil
        VStack(spacing: DS.Space.m) {
            SearchField("Find a presentation", text: $search, typesAtOnce: true, move: { if isLooking { cursor.move($0, in: rows) } else { isLooking = true } }, submit: { if let u = aim { pick(u.path) } }).onChange(of: search) { cursor.reset(); isLooking = !search.isEmpty }
            ScrollViewReader { place in ScrollView { LazyVStack(spacing: 2) { ForEach(hits, id: \.url) { x in
                Button { pick(x.url.path) } label: { HStack { Text(x.url.deletingPathExtension().lastPathComponent).lineLimit(1); Spacer(minLength: DS.Space.m); Text(x.library).font(DS.caption).foregroundStyle(DS.ink3) }.dsRow(selected: aim.map { $0 == x.url } ?? (x.url.path == current)) }.buttonStyle(.plain)
            } } ; if hits.isEmpty { Text(all.isEmpty ? "The libraries are empty" : "Nothing found").font(DS.small).foregroundStyle(DS.ink3).padding(DS.Space.xl) } }.onChange(of: aim) { if let aim { place.scrollTo(aim) } } }.frame(height: 300)
        }.padding(DS.Space.l).frame(width: 340).background(DS.panel).foregroundStyle(DS.ink)
            .onAppear { let ws = tools.context.workspace; all = ws.libraries.flatMap { l in ws.presentations(in: l).map { (l.name, $0) } } }
    }
}
struct SlideChoice: View {
    let tools: LiveTools, path: String, cue: String, pick: (String) -> Void
    var body: some View {
        // Opening the file is fine here: the editor shows a handful of steps, and documents stay open once read.
        let seq = FileManager.default.fileExists(atPath: path) ? (try? tools.context.documents.document(URL(fileURLWithPath: path)))?.sequence() ?? [] : []
        if !seq.isEmpty {
            let i = seq.firstIndex { $0.cue.id == cue }
            Choice("Slide", current: i.map { title(seq[$0].group.name, seq[$0].cue, $0) }) { ForEach(seq.indices, id: \.self) { n in Tick(title(seq[n].group.name, seq[n].cue, n), n == i) { pick(seq[n].cue.id) } } }
        }
    }
    private func title(_ group: String, _ c: ProCue, _ i: Int) -> String {
        let words = c.slide?.elements.lazy.map(RichText.plain).first { !$0.isEmpty }?.replacingOccurrences(of: "\\s+", with: " ", options: .regularExpression).prefix(40) ?? ""
        return "\(i + 1) · \(group)" + (words.isEmpty ? "" : " · \(words)")
    }
}
