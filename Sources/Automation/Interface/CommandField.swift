import SwiftUI
import Core
import ProFormat
import Render

/// Shows a command in plain words and opens the list to pick another.
struct CommandField: View {
    let context: AppContext
    @Binding var command: Command?
    @State private var isOpen = false
    var body: some View {
        Button { isOpen = true } label: {
            HStack(spacing: 6) {
                Image(systemName: command.map(CommandText.symbol) ?? "plus.circle").foregroundStyle(.secondary).frame(width: 18)
                Text(command.map { CommandText(context).title($0) } ?? "Choose an action…").lineLimit(1).truncationMode(.middle).foregroundStyle(command == nil ? .secondary : .primary)
                Spacer(minLength: 0); Image(systemName: "chevron.up.chevron.down").font(.caption2).foregroundStyle(.tertiary)
            }.padding(.horizontal, 8).frame(minHeight: 26).background(.quaternary.opacity(0.6), in: .rect(cornerRadius: 6)).contentShape(.rect)
        }.buttonStyle(.plain).help(command.map { CommandText(context).title($0) } ?? "Choose what happens")
            .popover(isPresented: $isOpen, arrowEdge: .bottom) { CommandPicker(context: context) { command = $0; isOpen = false } }
    }
}

struct CommandPicker: View {
    let context: AppContext, pick: (Command) -> Void
    @State private var section = "Slides"
    @State private var search = ""
    @State private var library: URL?
    @State private var presentation: URL?
    @State private var stageText = ""
    @State private var midiText = ""
    @State private var problem: String?
    @State private var tokens: [String: String] = [:]
    private var text: CommandText { CommandText(context) }
    private static let presentations = "From a presentation", typed = "Typed text and MIDI"

    var body: some View {
        let all = text.sections()
        HStack(spacing: 0) {
            List(selection: Binding(get: { section }, set: { section = $0 ?? section; search = "" })) {
                ForEach(names(all), id: \.self) { Text($0).tag($0) }
            }.listStyle(.sidebar).frame(width: 160)
            Divider()
            VStack(spacing: 0) {
                switch section {
                case Self.presentations: presentationList
                case Self.typed: typedForm
                default:
                    TextField("Search", text: $search).textFieldStyle(.roundedBorder).padding(8)
                    let found = (all.first { $0.title == section }?.commands ?? []).filter { search.isEmpty || text.title($0).localizedStandardContains(search) }
                    List(found, id: \.self) { c in
                        Button { pick(c) } label: { Label(text.title(c), systemImage: CommandText.symbol(c)).lineLimit(1).frame(maxWidth: .infinity, alignment: .leading).contentShape(.rect) }.buttonStyle(.plain)
                    }.overlay { if found.isEmpty { ContentUnavailableView("Nothing found", systemImage: "magnifyingglass") } }
                }
            }.frame(maxWidth: .infinity, maxHeight: .infinity)
        }.frame(width: 560, height: 380)
    }
    private func names(_ all: [CommandText.Section]) -> [String] {
        var n = all.map(\.title); n.insert(Self.presentations, at: min(1, n.count)); return n + [Self.typed]
    }
    @ViewBuilder private var presentationList: some View {
        let libraries = context.workspace.libraries, current = library.flatMap { u in libraries.first { $0.url == u } } ?? libraries.first
        if let u = presentation, let d = try? context.documents.document(u) {
            HStack { Button { presentation = nil } label: { Label("All presentations", systemImage: "chevron.left") }.buttonStyle(.borderless); Spacer(); Text(u.deletingPathExtension().lastPathComponent).font(.headline).lineLimit(1) }.padding(8)
            List {
                Section("Timeline") {
                    Button("Play the timeline") { pick(.timeline(presentation: u.path, play: true)) }.buttonStyle(.plain)
                    Button("Pause the timeline") { pick(.timeline(presentation: u.path, play: false)) }.buttonStyle(.plain)
                }
                Section("Slides") {
                    ForEach(Array(unique(d.content).enumerated()), id: \.element.cue.id) { i, s in
                        Button { pick(.slide(presentation: u.path, cue: s.cue.id)) } label: {
                            HStack { if let slide = s.cue.slide { SlideThumbnail(slide, width: 72).frame(width: 72).clipShape(.rect(cornerRadius: 3)) }
                                Text("\(i + 1)").foregroundStyle(.secondary).monospacedDigit(); Text(s.group.name).lineLimit(1); Spacer() }.contentShape(.rect)
                        }.buttonStyle(.plain)
                    }
                }
            }
        } else {
            HStack {
                Picker("Library", selection: Binding(get: { current?.url }, set: { library = $0 })) { ForEach(libraries) { Text($0.name).tag(Optional($0.url)) } }.labelsHidden().frame(width: 130)
                TextField("Search", text: $search).textFieldStyle(.roundedBorder)
            }.padding(8)
            let files = current.map { context.workspace.presentations(in: $0) }?.filter { search.isEmpty || $0.deletingPathExtension().lastPathComponent.localizedStandardContains(search) } ?? []
            List(files, id: \.self) { u in Button { presentation = u } label: { HStack { Text(u.deletingPathExtension().lastPathComponent).lineLimit(1); Spacer(); Image(systemName: "chevron.right").foregroundStyle(.tertiary) }.contentShape(.rect) }.buttonStyle(.plain) }
                .overlay { if files.isEmpty { ContentUnavailableView("No presentations here", systemImage: "rectangle.on.rectangle", description: Text("Choose another library or change the search.")) } }
        }
    }
    private func unique(_ p: ProPresentation) -> [(group: ProGroup, cue: ProCue)] { var seen: Set<String> = []; return p.sequence().filter { seen.insert($0.cue.id).inserted } }

    private var typedForm: some View {
        Form {
            Section("Stage message") {
                TextField("Text", text: $stageText, axis: .vertical).lineLimit(1...3)
                Button(stageText.isEmpty ? "Clear the stage message" : "Use this text") { pick(.stageMessage(stageText)) }
            }
            let messages = context.workspace.messages.items.filter { !CommandText.tokens(in: $0.template).isEmpty }
            if !messages.isEmpty {
                Section("Message with text to fill in") {
                    ForEach(messages) { m in
                        let names = CommandText.tokens(in: m.template)
                        DisclosureGroup(m.name) {
                            ForEach(names, id: \.self) { n in TextField(n, text: Binding(get: { tokens["\(m.id)\(n)"] ?? "" }, set: { tokens["\(m.id)\(n)"] = $0 })) }
                            Button("Show with this text") { pick(.message(m.id, tokens: Dictionary(uniqueKeysWithValues: names.map { ($0, tokens["\(m.id)\($0)"] ?? "") }))) }
                        }
                    }
                }
            }
            Section("Send MIDI") {
                MIDIComposer { pick(.midi($0)) }
                TextField("Bytes, such as 90 3C 7F", text: $midiText).font(.body.monospaced())
                Button("Use these bytes") {
                    let b = midiText.split(whereSeparator: { " ,".contains($0) }).map { UInt8($0, radix: 16) }
                    if !b.contains(nil), MIDIMessage.split(b.compactMap { $0 }) != nil { pick(.midi(b.compactMap { $0 })) } else { problem = "These bytes are not a MIDI message." }
                }.disabled(midiText.isEmpty)
                if let problem { Text(problem).foregroundStyle(.orange) }
            }
        }.formStyle(.grouped)
    }
}

/// Puts a note, control or program message together without knowing its bytes.
private struct MIDIComposer: View {
    let use: ([UInt8]) -> Void
    @State private var kind = MIDIMessage.Kind.note
    @State private var channel = 1
    @State private var number = 60
    @State private var value = 100
    var body: some View {
        Picker("Message", selection: $kind) { Text("Note").tag(MIDIMessage.Kind.note); Text("Release note").tag(MIDIMessage.Kind.noteOff); Text("Control").tag(MIDIMessage.Kind.control); Text("Program").tag(MIDIMessage.Kind.program) }
        Stepper("Channel \(channel)", value: $channel, in: 1...16)
        if kind == .program { Stepper("Program \(number + 1)", value: $number, in: 0...127) }
        else { Stepper(kind == .control ? "Control \(number)" : "\(MIDIMessage.noteName(number)) (\(number))", value: $number, in: 0...127) }
        if kind == .note || kind == .control { Stepper(kind == .note ? "Velocity \(value)" : "Value \(value)", value: $value, in: 0...127) }
        Button("Use this message") { use(MIDIMessage.make(kind, channel: channel, number: number, value: value)) }
    }
}

/// Titles and explanations used by every page here.
struct PageSection<C: View>: View {
    let title: String, note: String?; @ViewBuilder let content: C
    init(_ title: String, note: String? = nil, @ViewBuilder content: () -> C) { self.title = title; self.note = note; self.content = content() }
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text(title).font(.headline)
            if let note { Text(note).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true) }
            content
        }.frame(maxWidth: .infinity, alignment: .leading).padding(14).background(.quaternary.opacity(0.35), in: .rect(cornerRadius: 10))
    }
}
/// A number field that applies when editing ends, so half-typed ports do nothing.
struct PortField: View {
    @Binding var port: UInt16
    @State private var text = ""
    @FocusState private var focused: Bool
    var body: some View {
        TextField("Port", text: $text).frame(width: 80).textFieldStyle(.roundedBorder).monospacedDigit().focused($focused).accessibilityLabel("Port")
            .onAppear { text = String(port) }.onChange(of: port) { text = String(port) }.onSubmit(apply).onChange(of: focused) { if !focused { apply() } }
    }
    private func apply() { if let p = UInt16(text), p >= 1024 { if p != port { port = p } } else { text = String(port) } }
}
