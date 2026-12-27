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
    private static let lane = 44.0, ruler = 26.0

    var body: some View {
        VStack(spacing: 0) {
            if let t = player.timeline {
                bar(t); transport(t); Hairline()
                tracks(t).frame(height: Self.ruler + Self.lane * 3 + 30)
                Hairline(); list(t)
            } else {
                EmptyState("timeline.selection", "Choose a presentation", hint: "Its timeline runs slides and actions in time with sound.") { Button("Choose…") { picksPresentation = true }.buttonStyle(.ds(.primary)).popover(isPresented: $picksPresentation, arrowEdge: .bottom) { presentationPicker } }
            }
        }.toggleStyle(.ds).background(WindowUndo(undo: player.undo))
            .onAppear { if player.timeline == nil, let u = documents.current?.url ?? player.library.store.items.last.map(player.library.url) { player.open(u) }; startText = start }
            .onChange(of: player.timeline?.id) { selected = []; scale = 0; startText = start }
            .task(id: player.timeline?.audio?.path) { wave = await loadWave() }
    }
    private func bar(_ t: Timeline) -> some View {
        HStack(spacing: DS.Space.m) {
            Button { picksPresentation = true } label: { ChoiceFace(title: player.library.url(t).deletingPathExtension().lastPathComponent, symbol: "rectangle.on.rectangle") }
                .buttonStyle(.plain).popover(isPresented: $picksPresentation, arrowEdge: .bottom) { presentationPicker }.help("Choose whose timeline to open")
            if let d = documents.current, d.url != player.document?.url { Button("Use “\(d.url.deletingPathExtension().lastPathComponent)”") { player.open(d.url) }.buttonStyle(.ds()).help("Open the timeline of the presentation in the main window") }
            Spacer()
            Menu {
                ForEach(model.context.workspace.media.items.filter(\.isAudio)) { p in Section(p.name) { ForEach(p.items) { i in Button(i.name) { setAudio(i) } } } }
                Button("Choose a file…", action: chooseAudio)
                if t.audio != nil { Divider(); Button("Remove sound") { player.edit("Remove sound") { $0.audio = nil; $0.audioLength = nil } } }
            } label: { ChoiceFace(title: t.audio?.name ?? "Add sound", symbol: "waveform", isEmpty: t.audio == nil) }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("Sound that plays with this timeline").accessibilityLabel("Sound")
        }.padding([.horizontal, .top], DS.Space.l)
    }
    private var presentationPicker: some View {
        VStack(spacing: 0) {
            let used = Set(player.library.store.items.map(\.path))
            let all = model.context.workspace.libraries.flatMap { l in model.context.workspace.presentations(in: l).map { ($0, l.name) } }.filter { search.isEmpty || $0.0.deletingPathExtension().lastPathComponent.localizedStandardContains(search) }
            TextField("Search", text: $search, prompt: placeholder("Search")).dsField().onSubmit { if let u = all.first?.0 { choose(u) } }.padding(DS.Space.m)
            ScrollView { LazyVStack(spacing: 2) { ForEach(all, id: \.0) { u, l in
                Button { choose(u) } label: { HStack(spacing: DS.Space.m) {
                    Text(u.deletingPathExtension().lastPathComponent).lineLimit(1); Spacer(minLength: 0)
                    if used.contains(player.library.key(u)) { Image(systemName: "timeline.selection").font(DS.small).foregroundStyle(DS.ink2).help("Has a timeline").accessibilityLabel("Has a timeline") }
                    Text(l).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1)
                }.dsRow(selected: player.document?.url == u) }.buttonStyle(.plain)
            } }.padding([.horizontal, .bottom], DS.Space.m) }.overlay { if all.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: "Try another word.") } }
        }.frame(width: 360, height: 380).dsText()
    }
    private func choose(_ u: URL) { player.open(u); picksPresentation = false; search = "" }

    // MARK: Transport
    private func transport(_ t: Timeline) -> some View {
        HStack(spacing: DS.Space.m) {
            IconButton("backward.end.fill", "Back to the beginning") { player.seek(0) }.keyboardShortcut(.leftArrow, modifiers: .command)
            Button { player.isPlaying ? player.pause() : player.play() } label: { Image(systemName: player.isPlaying ? "pause.fill" : "play.fill").frame(width: 24) }.buttonStyle(.ds(.primary)).keyboardShortcut(.space, modifiers: []).help(player.isPlaying ? "Pause" : "Play").accessibilityLabel(player.isPlaying ? "Pause" : "Play").disabled(t.end == 0 && !player.isRecording)
            IconButton("repeat", "Start again at the end", active: t.loops) { player.edit("Loop") { $0.loops.toggle() } }
            Button { player.isRecording.toggle() } label: { Label(player.isRecording ? "Recording" : "Record", systemImage: player.isRecording ? "record.circle.fill" : "record.circle") }.buttonStyle(.ds(.outline)).background(player.isRecording ? DS.selected : .clear, in: .capsule).help("Everything you run lands on the timeline at the current time").accessibilityAddTraits(player.isRecording ? .isSelected : [])
            HStack(alignment: .firstTextBaseline, spacing: DS.Space.s) {
                Text(Self.time(player.position)).font(DS.digits(22)).accessibilityLabel("Position")
                Text("of \(Self.time(t.end))").font(DS.small).foregroundStyle(DS.ink3).monospacedDigit()
            }.padding(.leading, DS.Space.m)
            Spacer()
            Toggle("Follow timecode", isOn: Binding(get: { t.followsTimecode }, set: { v in player.edit("Follow timecode") { $0.followsTimecode = v } })).fixedSize().help("Moves with the timecode Amvon receives")
            if t.followsTimecode {
                TextField("Start", text: $startText).monospacedDigit().multilineTextAlignment(.center).frame(width: 92).dsField().fixedSize().help("Timecode at which this timeline begins").accessibilityLabel("Timecode at the beginning").onSubmit { if let c = Timecode(text: startText, rate: .video30) { player.edit("Timecode start") { $0.timecodeStart = c.time } }; startText = start }
            }
        }.padding(DS.Space.l)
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
        HStack(alignment: .top, spacing: 0) {
            VStack(alignment: .leading, spacing: 0) {
                Color.clear.frame(height: Self.ruler)
                ForEach(["Slides", "Actions", "Sound"], id: \.self) { Text($0).font(DS.small).foregroundStyle(DS.ink3).frame(height: Self.lane) }
                HStack(spacing: 0) { IconButton("minus.magnifyingglass", "Show more time", size: 26) { zoom(1 / 1.6, t) }; IconButton("plus.magnifyingglass", "Show more detail", size: 26) { zoom(1.6, t) } }.offset(x: -7).frame(height: 28)
            }.padding(.leading, DS.Space.l).frame(width: 84, alignment: .leading)
            area(t)
        }
    }
    private func span(_ t: Timeline) -> Double { max(t.end, player.position, 10) * 1.04 }
    /// Zero means that everything fits.
    private func zoom(_ by: Double, _ t: Timeline) { let fit = visibleWidth / span(t), k = max(scale, fit) * by; scale = k <= fit ? 0 : min(400, k) }
    private func area(_ t: Timeline) -> some View {
        GeometryReader { g in
            let span = span(t), k = max(scale, g.size.width / span), width = max(g.size.width, span * k)
            ScrollView(.horizontal) {
                ZStack(alignment: .topLeading) {
                    rulerView(k, width).contentShape(.rect).gesture(DragGesture(minimumDistance: 0).onChanged { player.seek($0.location.x / k) })
                    Group { ForEach(0..<3, id: \.self) { i in RoundedRectangle(cornerRadius: DS.Radius.s).fill(DS.well).frame(width: width, height: Self.lane - 4).offset(y: Self.ruler + Self.lane * Double(i) + 2) } }.onTapGesture { selected = [] }
                    waveform(t, k).offset(y: Self.ruler + Self.lane * 2)
                    ForEach(t.cues) { c in block(c, t, k).offset(x: x(c, k), y: Self.ruler + (c.isSlide ? 0 : Self.lane) + 4) }
                    Rectangle().fill(.white).frame(width: 1.5, height: Self.ruler + Self.lane * 3 - 12).offset(x: player.position * k - 0.75, y: 12).allowsHitTesting(false)
                }.frame(width: width, height: Self.ruler + Self.lane * 3, alignment: .topLeading)
            }.onAppear { visibleWidth = g.size.width }.onChange(of: g.size.width) { visibleWidth = g.size.width }
        }.padding(.trailing, DS.Space.l)
    }
    private func x(_ c: TimelineCue, _ k: Double) -> Double { max(0, c.time * k + (selected.contains(c.id) && drag != nil ? drag!.by * k : 0)) }
    private func rulerView(_ k: Double, _ w: Double) -> some View {
        Canvas { g, size in
            let step = [0.1, 0.5, 1, 5, 10, 30, 60, 300, 600, 1800, 3600].first { $0 * k >= 70 } ?? 3600
            for i in 0...Int(size.width / (step * k)) {
                let x = Double(i) * step * k, s = Double(i) * step, whole = Int(s.rounded())
                let label = step < 1 ? String(format: "%d:%04.1f", Int(s + 0.001) / 60, max(0, s - Double(Int(s + 0.001) / 60 * 60))) : whole >= 3600 ? String(format: "%d:%02d:%02d", whole / 3600, whole / 60 % 60, whole % 60) : String(format: "%d:%02d", whole / 60, whole % 60)
                g.fill(Path(CGRect(x: x, y: 16, width: 1, height: 8)), with: .color(DS.line2))
                g.draw(Text(label).font(DS.caption).foregroundStyle(DS.ink3), at: CGPoint(x: x + 5, y: 12), anchor: .leading)
            }
        }.frame(width: w, height: Self.ruler).accessibilityLabel("Time ruler")
    }
    private func waveform(_ t: Timeline, _ k: Double) -> some View {
        Canvas { g, size in
            guard !wave.isEmpty else { return }
            var p = Path()
            for i in 0..<Int(size.width / 2) { let v = Double(wave[min(wave.count - 1, i * 2 * wave.count / max(1, Int(size.width)))]), h = max(1, v * (size.height - 14)); p.addRect(CGRect(x: Double(i) * 2, y: (size.height - h) / 2, width: 1.2, height: h)) }
            g.fill(p, with: .color(DS.line3))
        }.frame(width: max(1, (t.audioLength ?? 0) * k), height: Self.lane).allowsHitTesting(false).accessibilityHidden(true)
    }
    private func block(_ c: TimelineCue, _ t: Timeline, _ k: Double) -> some View {
        let same = t.cues.filter { $0.isSlide == c.isSlide }, i = same.firstIndex { $0.id == c.id } ?? 0
        let room = (i + 1 < same.count ? same[i + 1].time : t.end) - c.time, info = slide(c)
        let width = max(12, min(c.isSlide ? .infinity : 170, room * k - 2)), on = selected.contains(c.id), shape = RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous)
        return HStack(spacing: DS.Space.s) {
            Rectangle().fill(info?.color ?? DS.ink4).frame(width: 3)
            if !c.isSlide { Image(systemName: CommandText.symbol(c.command)).foregroundStyle(DS.ink3) }
            Text(info?.title ?? model.text.title(c.command)).lineLimit(1)
            Spacer(minLength: 0)
        }.font(DS.caption).frame(width: width, height: Self.lane - 8).background(on ? DS.pressed : DS.raised).clipShape(shape)
            .overlay { if on { shape.strokeBorder(.white, lineWidth: 1.5) } }
            .contentShape(.rect).help("\(Self.time(c.time)): \(model.text.title(c.command))").accessibilityLabel("\(Self.time(c.time)), \(model.text.title(c.command))").accessibilityAddTraits(on ? .isSelected : [])
            .onTapGesture { pick(c.id) }
            .gesture(DragGesture(minimumDistance: 3).onChanged { v in
                if !selected.contains(c.id) { selected = [c.id] }
                let first = t.cues.filter { selected.contains($0.id) }.map(\.time).min() ?? 0
                drag = (c.id, max(-first, v.translation.width / k))
            }.onEnded { _ in if let by = drag?.by { player.edit("Move") { $0.cues = $0.cues.map { var c = $0; if selected.contains(c.id) { c.time = max(0, c.time + by) }; return c } } }; drag = nil })
            .contextMenu { Button("Delete") { if !selected.contains(c.id) { selected = [c.id] }; remove() } }
    }
    private func pick(_ id: UUID) {
        let cues = player.timeline?.cues ?? [], keys = NSEvent.modifierFlags
        if keys.contains(.command) { if selected.remove(id) == nil { selected.insert(id) } }
        else if keys.contains(.shift), let a = cues.firstIndex(where: { selected.contains($0.id) }), let b = cues.firstIndex(where: { $0.id == id }) { selected.formUnion(cues[min(a, b)...max(a, b)].map(\.id)) }
        else { selected = [id] }
    }
    private func slide(_ c: TimelineCue) -> (title: String, color: Color)? {
        guard case .slide(let path, let id) = c.command, let d = player.document ?? model.text.document(path) else { return nil }
        let seq = d.content.sequence()
        guard let i = c.position.flatMap({ seq.indices.contains($0) && seq[$0].cue.id == id ? $0 : nil }) ?? seq.firstIndex(where: { $0.cue.id == id }) else { return ("Deleted slide", DS.bad) }
        return ("\(i + 1) \(seq[i].group.name)", seq[i].group.color.map { Color(red: $0.r, green: $0.g, blue: $0.b) } ?? DS.ink4)
    }

    // MARK: List
    private func list(_ t: Timeline) -> some View {
        VStack(spacing: 0) {
            ScrollViewReader { scroll in
                ScrollView {
                    LazyVStack(spacing: 2) {
                        ForEach(t.cues) { c in
                            HStack(spacing: DS.Space.m) {
                                CueTime(time: c.time) { v in player.edit("Change time") { s in if let i = s.cues.firstIndex(where: { $0.id == c.id }) { s.cues[i].time = v } } }.frame(width: 84)
                                CommandField(context: model.context, command: Binding(get: { c.command }, set: { n in if let n { player.edit("Change action") { s in if let i = s.cues.firstIndex(where: { $0.id == c.id }) { s.cues[i].command = n; s.cues[i].position = nil } } } }), framed: false)
                            }.dsRow(selected: selected.contains(c.id)).onTapGesture { pick(c.id) }.id(c.id)
                                .contextMenu { Button("Play from here") { player.seek(c.time); player.play() }; Button("Delete") { if !selected.contains(c.id) { selected = [c.id] }; remove() } }
                        }
                    }.padding(DS.Space.m)
                }.listKeys(step: step, delete: remove).onChange(of: selected) { if selected.count == 1, let s = selected.first { scroll.scrollTo(s) } }
            }.overlay { if t.cues.isEmpty { EmptyState("record.circle", "No cues yet", hint: "Press Record, then Play, and run the show.") } }
            Hairline()
            HStack(spacing: DS.Space.xs) {
                Button { adding = true } label: { Label("Add cue at \(Self.time(player.position))", systemImage: "plus") }.buttonStyle(.ds()).popover(isPresented: $adding, arrowEdge: .top) { CommandPicker(context: model.context) { c in adding = false; player.edit("Add cue") { $0.cues.append(TimelineCue(time: player.position, command: c)) } } }
                IconButton("trash", "Delete", action: remove).disabled(selected.isEmpty)
                Spacer()
                Text(selected.count > 1 ? "\(selected.count) of \(t.cues.count) chosen" : t.cues.count == 1 ? "1 cue" : "\(t.cues.count) cues").font(DS.small).foregroundStyle(DS.ink3).padding(.trailing, DS.Space.m)
            }.padding(DS.Space.m)
        }
    }
    private func step(_ d: Int) {
        guard let cues = player.timeline?.cues, !cues.isEmpty else { return }
        let i = d > 0 ? cues.lastIndex { selected.contains($0.id) } : cues.firstIndex { selected.contains($0.id) }
        selected = [cues[min(cues.count - 1, max(0, (i ?? (d > 0 ? -1 : cues.count)) + d))].id]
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
        TextField("Time", text: $text).textFieldStyle(.plain).font(DS.body).monospacedDigit().focused($focused).accessibilityLabel("Time").onAppear { text = TimelineWindow.time(time) }.onChange(of: time) { text = TimelineWindow.time(time) }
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
