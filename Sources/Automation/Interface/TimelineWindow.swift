import SwiftUI
import AVFoundation
import UniformTypeIdentifiers
import Core
import ProFormat
import Render

struct TimelineWindow: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var player: TimelinePlayer
    @ObservedObject var documents: DocumentStore
    @State private var scale = 0.0
    @State private var selected: Set<UUID> = []
    @State private var drag: (id: UUID, by: Double)?
    @State private var wave: [Float] = []
    @State private var picksPresentation = false
    @State private var search = ""
    @State private var adding = false
    @State private var startText = ""
    @State private var visibleWidth = 900.0
    init(_ m: AutomationModel) { model = m; player = m.player; documents = m.context.documents }
    private static let lane = 44.0, ruler = 24.0

    var body: some View {
        VStack(spacing: 0) {
            bar
            Divider()
            if let t = player.timeline {
                transport(t); Divider()
                tracks(t).frame(height: Self.ruler + Self.lane * 3 + 26)
                Divider()
                list(t)
            } else {
                ContentUnavailableView { Label("No presentation chosen", systemImage: "timeline.selection") } description: { Text("A timeline shows slides and runs actions in time with a sound file.") } actions: { Button("Choose a presentation…") { picksPresentation = true } }.frame(maxWidth: .infinity, maxHeight: .infinity)
            }
        }.background(Color(red: 0.075, green: 0.086, blue: 0.11)).tint(.teal).background(WindowUndo(undo: player.undo))
            .onAppear { if player.timeline == nil, let u = documents.current?.url ?? player.library.store.items.last.map(player.library.url) { player.open(u) }; startText = start }
            .onChange(of: player.timeline?.id) { selected = []; scale = 0; startText = start }
            .task(id: player.timeline?.audio?.path) { wave = await loadWave() }
    }
    private var bar: some View {
        HStack(spacing: 10) {
            Button { picksPresentation = true } label: { Label(player.timeline.map { player.library.url($0).deletingPathExtension().lastPathComponent } ?? "Choose a presentation…", systemImage: "rectangle.on.rectangle").lineLimit(1) }
                .popover(isPresented: $picksPresentation, arrowEdge: .bottom) { presentationPicker }.help("Choose whose timeline to open")
            if let d = documents.current, d.url != player.document?.url { Button("Use “\(d.url.deletingPathExtension().lastPathComponent)”") { player.open(d.url) }.lineLimit(1).help("Open the timeline of the presentation in the main window") }
            Spacer()
            if let t = player.timeline {
                Menu {
                    ForEach(model.context.workspace.media.items.filter(\.isAudio)) { p in Section(p.name) { ForEach(p.items) { i in Button(i.name) { setAudio(i) } } } }
                    Button("Choose a file…", action: chooseAudio)
                    if t.audio != nil { Divider(); Button("Remove sound") { player.edit("Remove sound") { $0.audio = nil; $0.audioLength = nil } } }
                } label: { Label(t.audio?.name ?? "Add sound", systemImage: "waveform") }.fixedSize().help("Sound that plays with this timeline")
            }
        }.padding(10)
    }
    private var presentationPicker: some View {
        VStack(spacing: 8) {
            TextField("Search", text: $search).textFieldStyle(.roundedBorder)
            let all = model.context.workspace.libraries.flatMap { l in model.context.workspace.presentations(in: l).map { ($0, l.name) } }.filter { search.isEmpty || $0.0.deletingPathExtension().lastPathComponent.localizedStandardContains(search) }
            List(all, id: \.0) { u, l in Button { player.open(u); picksPresentation = false } label: { HStack { Text(u.deletingPathExtension().lastPathComponent).lineLimit(1); Spacer(); if player.library.store.items.contains(where: { $0.path == player.library.key(u) }) { Image(systemName: "timeline.selection").foregroundStyle(.teal).help("Has a timeline") }; Text(l).foregroundStyle(.secondary) }.contentShape(.rect) }.buttonStyle(.plain) }
        }.padding(10).frame(width: 360, height: 380)
    }

    // MARK: Transport
    private func transport(_ t: Timeline) -> some View {
        HStack(spacing: 12) {
            Button { player.seek(0) } label: { Image(systemName: "backward.end.fill") }.help("Back to the beginning").accessibilityLabel("Back to the beginning").keyboardShortcut(.leftArrow, modifiers: .command)
            Button { player.isPlaying ? player.pause() : player.play() } label: { Image(systemName: player.isPlaying ? "pause.fill" : "play.fill").frame(width: 26) }.buttonStyle(.borderedProminent).keyboardShortcut(.space, modifiers: []).help(player.isPlaying ? "Pause" : "Play").accessibilityLabel(player.isPlaying ? "Pause" : "Play").disabled(t.end == 0 && !player.isRecording)
            Toggle(isOn: $player.isRecording) { Label("Record", systemImage: "record.circle") }.toggleStyle(.button).tint(.red).help("Everything you run lands on the timeline at the current time")
            Toggle(isOn: Binding(get: { t.loops }, set: { v in player.edit("Loop") { $0.loops = v } })) { Image(systemName: "repeat") }.toggleStyle(.button).help("Start again at the end").accessibilityLabel("Loop")
            Text(Self.time(player.position)).font(.title2.monospacedDigit()).frame(width: 104, alignment: .trailing).accessibilityLabel("Position")
            Text("of \(Self.time(t.end))").foregroundStyle(.secondary).monospacedDigit()
            Spacer()
            Toggle("Follow timecode", isOn: Binding(get: { t.followsTimecode }, set: { v in player.edit("Follow timecode") { $0.followsTimecode = v } })).help("Moves with the timecode Amvon receives")
            if t.followsTimecode {
                Text("from").foregroundStyle(.secondary)
                TextField("Start", text: $startText).font(.body.monospacedDigit()).textFieldStyle(.roundedBorder).frame(width: 112).help("Timecode at which this timeline begins").onSubmit { if let c = Timecode(text: startText, rate: .video30) { player.edit("Timecode start") { $0.timecodeStart = c.time } }; startText = start }
            }
        }.padding(10)
    }
    private var start: String { Timecode(time: player.timeline?.timecodeStart ?? 0, rate: .video30).text }
    static func time(_ s: Double) -> String { let c = Int((max(0, s) * 100).rounded(.down)); return c >= 360_000 ? String(format: "%d:%02d:%02d.%02d", c / 360_000, c / 6000 % 60, c / 100 % 60, c % 100) : String(format: "%d:%02d.%02d", c / 6000, c / 100 % 60, c % 100) }
    /// Reads `75.5`, `1:15.5` or `1:02:03`.
    static func seconds(_ s: String) -> Double? {
        let p = s.replacingOccurrences(of: ",", with: ".").split(separator: ":", omittingEmptySubsequences: false).map { Double($0) }
        guard !p.isEmpty, p.count <= 3, !p.contains(where: { $0 == nil || $0! < 0 || !$0!.isFinite }) else { return nil }
        let v = p.reduce(0) { $0 * 60 + $1! }
        return v < 86400 ? v : nil
    }

    // MARK: Tracks
    private func tracks(_ t: Timeline) -> some View {
        GeometryReader { g in
            let span = max(t.end, player.position, 10) * 1.04, k = max(scale, g.size.width / span), width = max(g.size.width, span * k)
            ScrollView(.horizontal) {
                ZStack(alignment: .topLeading) {
                    rulerView(k, width).contentShape(.rect).gesture(DragGesture(minimumDistance: 0).onChanged { player.seek($0.location.x / k) })
                    Group {
                        lane("Slides", 0, width); lane("Actions", 1, width); lane(t.audio == nil ? "No sound" : "Sound", 2, width)
                    }.onTapGesture { selected = [] }
                    waveform(t, k).offset(y: Self.ruler + Self.lane * 2)
                    ForEach(t.cues) { c in block(c, t, k).offset(x: x(c, k), y: Self.ruler + (c.isSlide ? 0 : Self.lane) + 4) }
                    Rectangle().fill(player.isPlaying ? Color(red: 0.95, green: 0.33, blue: 0.31) : .teal).frame(width: 2, height: Self.ruler + Self.lane * 3).offset(x: player.position * k - 1).allowsHitTesting(false)
                }.frame(width: width, height: Self.ruler + Self.lane * 3, alignment: .topLeading)
            }.overlay(alignment: .bottomTrailing) {
                HStack(spacing: 4) {
                    Button { scale = max(0, k / 1.6 <= g.size.width / span ? 0 : k / 1.6) } label: { Image(systemName: "minus.magnifyingglass") }.help("Show more time").accessibilityLabel("Zoom out")
                    Button { scale = min(400, k * 1.6) } label: { Image(systemName: "plus.magnifyingglass") }.help("Show more detail").accessibilityLabel("Zoom in")
                }.buttonStyle(.borderless).padding(4)
            }
        }
    }
    private func x(_ c: TimelineCue, _ k: Double) -> Double { max(0, c.time * k + (selected.contains(c.id) && drag != nil ? drag!.by * k : 0)) }
    private func lane(_ title: String, _ i: Int, _ w: Double) -> some View {
        Rectangle().fill(Color.white.opacity(i % 2 == 0 ? 0.04 : 0.02)).frame(width: w, height: Self.lane - 1).overlay(alignment: .topLeading) { Text(title).font(.caption2).foregroundStyle(.tertiary).padding(3) }.offset(y: Self.ruler + Self.lane * Double(i))
    }
    private func rulerView(_ k: Double, _ w: Double) -> some View {
        Canvas { g, size in
            let step = [0.1, 0.5, 1, 5, 10, 30, 60, 300, 600, 1800, 3600].first { $0 * k >= 70 } ?? 3600
            for i in 0...Int(size.width / (step * k)) {
                let x = Double(i) * step * k
                g.fill(Path(CGRect(x: x, y: 14, width: 1, height: 10)), with: .color(.white.opacity(0.3)))
                g.draw(Text(step < 1 ? String(format: "%.1f", Double(i) * step) : Timecode(time: Double(i) * step, rate: .film24).text.dropLast(3).description.replacingOccurrences(of: "^00:", with: "", options: .regularExpression)).font(.caption2).foregroundStyle(.secondary), at: CGPoint(x: x + 4, y: 9), anchor: .leading)
            }
        }.frame(width: w, height: Self.ruler).background(Color.white.opacity(0.05)).accessibilityLabel("Time ruler")
    }
    private func waveform(_ t: Timeline, _ k: Double) -> some View {
        Canvas { g, size in
            guard !wave.isEmpty else { return }
            var p = Path()
            for i in 0..<Int(size.width / 2) { let v = Double(wave[min(wave.count - 1, i * 2 * wave.count / max(1, Int(size.width)))]), h = max(1, v * (size.height - 8)); p.addRect(CGRect(x: Double(i) * 2, y: (size.height - h) / 2, width: 1.2, height: h)) }
            g.fill(p, with: .color(.teal.opacity(0.7)))
        }.frame(width: max(1, (t.audioLength ?? 0) * k), height: Self.lane - 1).allowsHitTesting(false).accessibilityHidden(true)
    }
    private func block(_ c: TimelineCue, _ t: Timeline, _ k: Double) -> some View {
        let same = t.cues.filter { $0.isSlide == c.isSlide }, i = same.firstIndex { $0.id == c.id } ?? 0
        let room = (i + 1 < same.count ? same[i + 1].time : t.end) - c.time, info = slide(c)
        let width = max(12, min(c.isSlide ? .infinity : 170, room * k - 2)), on = selected.contains(c.id)
        return HStack(spacing: 4) {
            Rectangle().fill(info?.color ?? .teal).frame(width: 4)
            if !c.isSlide { Image(systemName: CommandText.symbol(c.command)).font(.caption) }
            Text(info?.title ?? model.text.title(c.command)).font(.caption).lineLimit(1)
            Spacer(minLength: 0)
        }.frame(width: width, height: Self.lane - 9).background(Color.white.opacity(on ? 0.26 : 0.12), in: .rect(cornerRadius: 5)).clipShape(.rect(cornerRadius: 5))
            .overlay { if on { RoundedRectangle(cornerRadius: 5).stroke(.teal, lineWidth: 1.5) } }
            .contentShape(.rect).help("\(Self.time(c.time)): \(model.text.title(c.command))").accessibilityLabel("\(Self.time(c.time)), \(model.text.title(c.command))")
            .onTapGesture { pick(c.id) }
            .gesture(DragGesture(minimumDistance: 3).onChanged { v in
                if !selected.contains(c.id) { selected = [c.id] }
                let first = t.cues.filter { selected.contains($0.id) }.map(\.time).min() ?? 0
                drag = (c.id, max(-first, v.translation.width / k))
            }.onEnded { _ in if let by = drag?.by { player.edit("Move") { $0.cues = $0.cues.map { var c = $0; if selected.contains(c.id) { c.time = max(0, c.time + by) }; return c } } }; drag = nil })
            .contextMenu { Button("Delete") { if !selected.contains(c.id) { selected = [c.id] }; remove() } }
    }
    private func pick(_ id: UUID) { if NSEvent.modifierFlags.contains(.command) { if selected.remove(id) == nil { selected.insert(id) } } else { selected = [id] } }
    private func slide(_ c: TimelineCue) -> (title: String, color: Color)? {
        guard case .slide(let path, let id) = c.command, let d = player.document ?? model.text.document(path) else { return nil }
        let seq = d.content.sequence()
        guard let i = c.position.flatMap({ seq.indices.contains($0) && seq[$0].cue.id == id ? $0 : nil }) ?? seq.firstIndex(where: { $0.cue.id == id }) else { return ("Deleted slide", .orange) }
        return ("\(i + 1) \(seq[i].group.name)", seq[i].group.color.map { Color(red: $0.r, green: $0.g, blue: $0.b) } ?? .teal)
    }

    // MARK: List
    private func list(_ t: Timeline) -> some View {
        VStack(spacing: 0) {
            Table(t.cues, selection: $selected) {
                TableColumn("Time") { c in CueTime(time: c.time) { v in player.edit("Change time") { s in if let i = s.cues.firstIndex(where: { $0.id == c.id }) { s.cues[i].time = v } } } }.width(100)
                TableColumn("Action") { c in CommandField(context: model.context, command: Binding(get: { c.command }, set: { n in if let n { player.edit("Change action") { s in if let i = s.cues.firstIndex(where: { $0.id == c.id }) { s.cues[i].command = n; s.cues[i].position = nil } } } })) }
            }.onDeleteCommand(perform: remove)
                .overlay { if t.cues.isEmpty { ContentUnavailableView("No cues yet", systemImage: "record.circle", description: Text("Press Record, then Play, and run the show. Every slide and action lands at its moment.")) } }
            Divider()
            HStack {
                Button { adding = true } label: { Label("Add cue at \(Self.time(player.position))", systemImage: "plus") }.popover(isPresented: $adding, arrowEdge: .top) { CommandPicker(context: model.context) { c in adding = false; player.edit("Add cue") { $0.cues.append(TimelineCue(time: player.position, command: c)) } } }
                Button("Delete", action: remove).disabled(selected.isEmpty)
                Spacer()
                Text(t.cues.count == 1 ? "1 cue" : "\(t.cues.count) cues").foregroundStyle(.secondary)
            }.padding(8)
        }
    }
    private func remove() { let s = selected; selected = []; player.edit("Delete") { $0.cues.removeAll { s.contains($0.id) } } }

    // MARK: Sound
    private func chooseAudio() {
        let p = NSOpenPanel(); p.allowedContentTypes = [.audio]; p.message = "Choose the sound for this timeline"
        if p.runModal() == .OK, let u = p.url { setAudio(MediaItem(name: u.deletingPathExtension().lastPathComponent, path: u.path, kind: .audio)) }
    }
    private func setAudio(_ i: MediaItem) {
        var a = i; a.id = UUID(); a.inPoint = 0; a.outPoint = nil; a.playback = .stop
        let length = (try? AVAudioFile(forReading: URL(fileURLWithPath: a.path))).map { Double($0.length) / $0.processingFormat.sampleRate }
        guard let length, length > 0 else { NSAlert(error: CocoaError(.fileReadCorruptFile, userInfo: [NSLocalizedDescriptionKey: "“\(a.name)” cannot be read as sound."])).runModal(); return }
        player.edit("Add sound") { $0.audio = a; $0.audioLength = length }
    }
    private func loadWave() async -> [Float] {
        guard let path = player.timeline?.audio?.path else { return [] }
        return await Task.detached(priority: .utility) { Waveform.peaks(URL(fileURLWithPath: path), count: 4000) }.value
    }
}
enum Waveform {
    /// Loudest sample in each of `count` equal parts, scaled so the loudest part is 1.
    static func peaks(_ u: URL, count: Int) -> [Float] {
        guard let f = try? AVAudioFile(forReading: u), f.length > 0, let b = AVAudioPCMBuffer(pcmFormat: f.processingFormat, frameCapacity: 65536) else { return [] }
        var out = [Float](repeating: 0, count: count), at = 0
        while (try? f.read(into: b)) != nil, b.frameLength > 0, let d = b.floatChannelData {
            for i in stride(from: 0, to: Int(b.frameLength), by: 4) { let k = min(count - 1, (at + i) * count / Int(f.length)); out[k] = max(out[k], abs(d[0][i])) }
            at += Int(b.frameLength)
        }
        let top = max(out.max() ?? 0, 0.0001)
        return out.map { $0 / top }
    }
}
private struct CueTime: View {
    let time: Double, set: (Double) -> Void
    @State private var text = ""
    @FocusState private var focused: Bool
    var body: some View {
        TextField("Time", text: $text).monospacedDigit().focused($focused).onAppear { text = TimelineWindow.time(time) }.onChange(of: time) { text = TimelineWindow.time(time) }
            .onSubmit(apply).onChange(of: focused) { if !focused { apply() } }
    }
    private func apply() { if text != TimelineWindow.time(time), let s = TimelineWindow.seconds(text) { set(s) } else { text = TimelineWindow.time(time) } }
}

/// Gives this window its own Undo: the app's menu asks the window's delegate.
struct WindowUndo: NSViewRepresentable {
    let undo: UndoManager
    final class Holder: NSView, NSWindowDelegate {
        var undo: UndoManager?
        override func viewDidMoveToWindow() { if let w = window, w.delegate == nil || w.delegate === self { w.delegate = self } }
        func windowWillReturnUndoManager(_ window: NSWindow) -> UndoManager? { undo }
    }
    func makeNSView(context: Context) -> Holder { let h = Holder(); h.undo = undo; return h }
    func updateNSView(_ v: Holder, context: Context) { v.undo = undo }
}
