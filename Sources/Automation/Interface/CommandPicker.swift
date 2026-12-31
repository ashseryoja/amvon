import SwiftUI
import Core
import ProFormat
import Render

/// Everything a cue, event or button can do. Type to search, arrows to move, Return to choose.
struct CommandPicker: View {
    let context: AppContext, pick: (Command) -> Void
    private struct Row: Identifiable { var id: String, title: String, detail = "", symbol = "", slide: ProSlide? = nil, leadsOn = false, act: () -> Void }
    @State private var section = "Slides"
    @State private var search = ""
    @State private var presentation: URL?
    @State private var cursor = ListCursor<String>()
    private static let presentations = "Presentations", typed = "MIDI"

    var body: some View {
        let all = CommandList(context).sections(), rows = rows(all), ids = rows.map(\.id)
        HStack(spacing: 0) {
            ScrollView { VStack(spacing: 2) { ForEach(names(all), id: \.self) { n in Button { section = n; search = ""; presentation = nil; cursor.reset() } label: { Text(n).lineLimit(1).dsRow(selected: section == n && search.isEmpty) }.buttonStyle(.plain) } }.padding(DS.Space.m) }.frame(width: 156)
            Hairline(vertical: true)
            VStack(spacing: 0) {
                HStack(spacing: DS.Space.s) {
                    if presentation != nil { IconButton("chevron.left", "All presentations") { presentation = nil; cursor.reset() } }
                    SearchField(presentation.map { "Slides of \($0.deletingPathExtension().lastPathComponent)" } ?? "Search every action", text: $search, typesAtOnce: true, move: { cursor.move($0, in: ids) }, submit: { let r = cursor.row(in: ids); rows.first { $0.id == r }?.act() })
                }.padding(DS.Space.m)
                if section == Self.typed, search.isEmpty { TypedCommands(context: context, pick: pick) } else { list(rows) }
            }.frame(maxWidth: .infinity, maxHeight: .infinity)
        }.frame(width: 580, height: 400).dsText().onChange(of: search) { cursor.reset() }
    }
    private func list(_ rows: [Row]) -> some View {
        let marked = cursor.row(in: rows.map(\.id))
        return ScrollViewReader { scroll in
            ScrollView {
                LazyVStack(spacing: 2) {
                    ForEach(rows) { r in
                        Button(action: r.act) {
                            HStack(spacing: DS.Space.m) {
                                if let s = r.slide { SlideThumbnail(s, width: 72).frame(width: 72).clipShape(.rect(cornerRadius: 4)) } else { Image(systemName: r.symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 18) }
                                Text(r.title).lineLimit(1).truncationMode(.middle); Spacer(minLength: 0)
                                if !r.detail.isEmpty { Text(r.detail).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1) }
                                if r.leadsOn { Image(systemName: "chevron.right").font(DS.caption).foregroundStyle(DS.ink4) }
                            }.padding(.vertical, r.slide == nil ? 0 : DS.Space.xs).dsRow(selected: r.id == marked)
                        }.buttonStyle(.plain).id(r.id)
                    }
                }.padding([.horizontal, .bottom], DS.Space.m)
            }.overlay { if rows.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: "Try another word.") } }
                .onChange(of: cursor) { if let marked { scroll.scrollTo(marked) } }
        }
    }
    private func names(_ all: [CommandList.Section]) -> [String] {
        var n = all.map(\.title); n.insert(Self.presentations, at: min(1, n.count)); return n + [Self.typed]
    }
    private func rows(_ all: [CommandList.Section]) -> [Row] {
        let wanted = SearchText(search)
        if let u = presentation, let d = try? context.documents.document(u) {
            var seen: Set<String> = []
            return [Row(id: "play", title: "Play the timeline", symbol: "play") { pick(.timeline(presentation: u.path, play: true)) }, Row(id: "pause", title: "Pause the timeline", symbol: "pause") { pick(.timeline(presentation: u.path, play: false)) }].filter { wanted.matches($0.title) }
                + d.sequence().enumerated().filter { seen.insert($0.element.cue.id).inserted }.compactMap { i, s in
                    let words = wanted.isEmpty ? "" : RemoteAPI.text(s.cue.slide)
                    return wanted.matches("\(i + 1) \(s.group.name) \(words)") ? Row(id: s.cue.id, title: "\(i + 1)  \(s.group.name)", slide: s.cue.slide, act: { pick(.slide(presentation: u.path, cue: s.cue.id)) }) : nil
                }
        }
        func commands(_ s: CommandList.Section) -> [Row] { s.commands.enumerated().compactMap { i, c in let t = c.title(in: context); return wanted.matches(t) ? Row(id: "\(s.title)\(i)", title: t, symbol: c.symbol) { pick(c) } : nil } }
        func files() -> [Row] {
            let libraries = context.workspace.libraries
            return libraries.flatMap { l in context.workspace.presentations(in: l).compactMap { u in
                let n = u.deletingPathExtension().lastPathComponent
                return wanted.matches(n) ? Row(id: u.path, title: n, detail: libraries.count > 1 ? l.name : "", symbol: "rectangle.on.rectangle", leadsOn: true) { presentation = u; search = ""; cursor.reset() } : nil
            } }
        }
        if !search.isEmpty { return all.flatMap(commands) + files() }
        return section == Self.presentations ? files() : all.first { $0.title == section }.map(commands) ?? []
    }
}

/// Actions with text or bytes of their own.
private struct TypedCommands: View {
    let context: AppContext, pick: (Command) -> Void
    @State private var bytes = ""
    @State private var problem: String?
    @State private var kind = MIDIMessage.Kind.note
    @State private var channel = 1
    @State private var number = 60
    @State private var value = 100
    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: DS.Space.m) {
                Block("Send MIDI") {
                    Field("Message") { Choice("Message", $kind, [(.note, "Note"), (.noteOff, "Release note"), (.control, "Control"), (.program, "Program")], look: .pill) }
                    Field("Channel") { NumberBox(label: "Channel", value: $channel, range: 1...16) }
                    Field(kind == .program ? "Program" : kind == .control ? "Control" : "Note \(MIDIWords.note(number))") { NumberBox(label: "Number", value: $number, range: 0...127, offset: kind == .program ? 1 : 0) }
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
