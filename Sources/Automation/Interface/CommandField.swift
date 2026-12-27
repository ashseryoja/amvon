import SwiftUI
import Core
import ProFormat
import Render

/// Shows a command in plain words and opens the list to pick another.
struct CommandField: View {
    let context: AppContext
    @Binding var command: Command?
    /// False inside a list row, which already has its own background.
    var framed = true
    @State private var isOpen = false
    var body: some View {
        let title = command.map { CommandText(context).title($0) }
        Button { isOpen = true } label: {
            HStack(spacing: DS.Space.m) {
                Image(systemName: command.map(CommandText.symbol) ?? "plus").font(DS.small).foregroundStyle(DS.ink3).frame(width: 18)
                Text(title ?? "Choose an action…").lineLimit(1).truncationMode(.middle).foregroundStyle(command == nil ? DS.ink3 : DS.ink)
                Spacer(minLength: 0); Image(systemName: "chevron.down").font(DS.caption).imageScale(.small).foregroundStyle(DS.ink4)
            }.font(DS.body).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).background(framed ? DS.raised : .clear, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).contentShape(.rect)
        }.buttonStyle(.plain).help(title ?? "Choose what happens").accessibilityLabel("Action").accessibilityValue(title ?? "Not chosen")
            .popover(isPresented: $isOpen, arrowEdge: .bottom) { CommandPicker(context: context) { command = $0; isOpen = false } }
    }
}

/// Everything a cue, event or button can do. Type to search, arrows to move, Return to choose.
struct CommandPicker: View {
    let context: AppContext, pick: (Command) -> Void
    private struct Row: Identifiable { var id: String, title: String, detail = "", symbol = "", slide: ProSlide? = nil, leadsOn = false, act: () -> Void }
    @State private var section = "Slides"
    @State private var search = ""
    @State private var presentation: URL?
    @State private var mark = 0
    @FocusState private var typing: Bool
    private var text: CommandText { CommandText(context) }
    private static let presentations = "Presentations", typed = "Text and MIDI"

    var body: some View {
        let all = text.sections(), rows = rows(all)
        HStack(spacing: 0) {
            ScrollView { VStack(spacing: 2) { ForEach(names(all), id: \.self) { n in Button { section = n; search = ""; presentation = nil; mark = 0 } label: { Text(n).lineLimit(1).dsRow(selected: section == n && search.isEmpty) }.buttonStyle(.plain) } }.padding(DS.Space.m) }.frame(width: 156)
            Hairline(vertical: true)
            VStack(spacing: 0) {
                HStack(spacing: DS.Space.s) {
                    if presentation != nil { IconButton("chevron.left", "All presentations") { presentation = nil; mark = 0 } }
                    TextField("Search", text: $search, prompt: placeholder(presentation.map { "Slides of \($0.deletingPathExtension().lastPathComponent)" } ?? "Search every action")).focused($typing).dsField()
                        .onKeyPress(.downArrow) { mark = min(rows.count - 1, mark + 1); return .handled }.onKeyPress(.upArrow) { mark = max(0, mark - 1); return .handled }
                        .onSubmit { if rows.indices.contains(mark) { rows[mark].act() } }.onChange(of: search) { mark = 0 }
                }.padding(DS.Space.m)
                if section == Self.typed, search.isEmpty { TypedCommands(context: context, pick: pick) } else { list(rows) }
            }.frame(maxWidth: .infinity, maxHeight: .infinity)
        }.frame(width: 580, height: 400).dsText().onAppear { typing = true }
    }
    private func list(_ rows: [Row]) -> some View {
        ScrollViewReader { scroll in
            ScrollView {
                LazyVStack(spacing: 2) {
                    ForEach(Array(rows.enumerated()), id: \.element.id) { i, r in
                        Button(action: r.act) {
                            HStack(spacing: DS.Space.m) {
                                if let s = r.slide { SlideThumbnail(s, width: 72).frame(width: 72).clipShape(.rect(cornerRadius: 4)) } else { Image(systemName: r.symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 18) }
                                Text(r.title).lineLimit(1).truncationMode(.middle); Spacer(minLength: 0)
                                if !r.detail.isEmpty { Text(r.detail).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1) }
                                if r.leadsOn { Image(systemName: "chevron.right").font(DS.caption).foregroundStyle(DS.ink4) }
                            }.padding(.vertical, r.slide == nil ? 0 : DS.Space.xs).dsRow(selected: i == mark)
                        }.buttonStyle(.plain).id(r.id)
                    }
                }.padding([.horizontal, .bottom], DS.Space.m)
            }.overlay { if rows.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: "Try another word.") } }
                .onChange(of: mark) { if rows.indices.contains(mark) { scroll.scrollTo(rows[mark].id) } }
        }
    }
    private func names(_ all: [CommandText.Section]) -> [String] {
        var n = all.map(\.title); n.insert(Self.presentations, at: min(1, n.count)); return n + [Self.typed]
    }
    private func rows(_ all: [CommandText.Section]) -> [Row] {
        func fits(_ s: String) -> Bool { search.isEmpty || s.localizedStandardContains(search) }
        if let u = presentation, let d = try? context.documents.document(u) {
            var seen: Set<String> = []
            return [Row(id: "play", title: "Play the timeline", symbol: "play") { pick(.timeline(presentation: u.path, play: true)) }, Row(id: "pause", title: "Pause the timeline", symbol: "pause") { pick(.timeline(presentation: u.path, play: false)) }].filter { fits($0.title) }
                + d.content.sequence().filter { seen.insert($0.cue.id).inserted }.enumerated().compactMap { i, s in
                    let words = search.isEmpty ? "" : RemoteAPI.text(s.cue.slide)
                    return fits("\(i + 1) \(s.group.name) \(words)") ? Row(id: s.cue.id, title: "\(i + 1)  \(s.group.name)", slide: s.cue.slide, act: { pick(.slide(presentation: u.path, cue: s.cue.id)) }) : nil
                }
        }
        func commands(_ s: CommandText.Section) -> [Row] { s.commands.enumerated().compactMap { i, c in let t = text.title(c); return fits(t) ? Row(id: "\(s.title)\(i)", title: t, symbol: CommandText.symbol(c)) { pick(c) } : nil } }
        func files() -> [Row] {
            let libraries = context.workspace.libraries
            return libraries.flatMap { l in context.workspace.presentations(in: l).compactMap { u in
                let n = u.deletingPathExtension().lastPathComponent
                return fits(n) ? Row(id: u.path, title: n, detail: libraries.count > 1 ? l.name : "", symbol: "rectangle.on.rectangle", leadsOn: true) { presentation = u; search = ""; mark = 0 } : nil
            } }
        }
        if !search.isEmpty { return all.flatMap(commands) + files() }
        return section == Self.presentations ? files() : all.first { $0.title == section }.map(commands) ?? []
    }
}

/// Actions with text or bytes of their own.
private struct TypedCommands: View {
    let context: AppContext, pick: (Command) -> Void
    @State private var stage = ""
    @State private var bytes = ""
    @State private var problem: String?
    @State private var tokens: [String: String] = [:]
    @State private var kind = MIDIMessage.Kind.note
    @State private var channel = 1
    @State private var number = 60
    @State private var value = 100
    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: DS.Space.m) {
                Block("Stage message") {
                    TextField("Stage message", text: $stage, prompt: placeholder("Text for the stage"), axis: .vertical).lineLimit(1...3).dsField()
                    Button(stage.isEmpty ? "Clear the stage message" : "Use this text") { pick(.stageMessage(stage)) }.buttonStyle(.ds(.outline))
                }
                ForEach(context.workspace.messages.items.filter { !CommandText.tokens(in: $0.template).isEmpty }) { m in
                    let names = CommandText.tokens(in: m.template)
                    Block("Message “\(m.name)”") {
                        ForEach(names, id: \.self) { n in TextField(n, text: Binding(get: { tokens["\(m.id)\(n)"] ?? "" }, set: { tokens["\(m.id)\(n)"] = $0 }), prompt: placeholder(n)).dsField() }
                        Button("Show with this text") { pick(.message(m.id, tokens: Dictionary(uniqueKeysWithValues: names.map { ($0, tokens["\(m.id)\($0)"] ?? "") }))) }.buttonStyle(.ds(.outline))
                    }
                }
                Block("Send MIDI") {
                    Field("Message") { Choice("Message", $kind, [(.note, "Note"), (.noteOff, "Release note"), (.control, "Control"), (.program, "Program")]) }
                    Field("Channel") { NumberBox(label: "Channel", value: $channel, range: 1...16) }
                    Field(kind == .program ? "Program" : kind == .control ? "Control" : "Note \(MIDIMessage.noteName(number))") { NumberBox(label: "Number", value: $number, range: 0...127, offset: kind == .program ? 1 : 0) }
                    if kind == .note || kind == .control { Field(kind == .note ? "Velocity" : "Value") { NumberBox(label: "Value", value: $value, range: 0...127) } }
                    Button("Use this message") { pick(.midi(MIDIMessage.make(kind, channel: channel, number: number, value: value))) }.buttonStyle(.ds(.outline))
                    TextField("Bytes", text: $bytes, prompt: placeholder("Or bytes, such as 90 3C 7F")).font(DS.mono).dsField().onSubmit(useBytes).padding(.top, DS.Space.m)
                    Button("Use these bytes", action: useBytes).buttonStyle(.ds(.outline)).disabled(bytes.isEmpty)
                    if let problem { StateLine(problem, .problem) }
                }
            }.padding([.horizontal, .bottom], DS.Space.l)
        }
    }
    private func useBytes() {
        let b = bytes.split(whereSeparator: { " ,".contains($0) }).map { UInt8($0, radix: 16) }
        if !b.contains(nil), MIDIMessage.split(b.compactMap { $0 }) != nil { pick(.midi(b.compactMap { $0 })) } else { problem = "These bytes are not a MIDI message." }
    }
}
