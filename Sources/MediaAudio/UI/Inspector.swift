import SwiftUI
import Core
import Render
import ProFormat

struct MediaInspector: View {
    @ObservedObject var engine: MediaEngine
    @ObservedObject var store: Store<MediaPlaylist>
    init(_ e: MediaEngine) { engine = e; store = e.context.workspace.media }
    var body: some View {
        Group {
            if let i = engine.library.item(engine.inspected) { ItemInspector(engine: engine, item: i).id(i.id) }
            else { EmptyState("slider.horizontal.3", "Nothing chosen", hint: "Right-click an item in the media or audio bin and choose Edit.") }
        }.background(WindowUndo { [undo = engine.context.undo] in undo.lists })
    }
}

private struct ItemInspector: View {
    let engine: MediaEngine, item: MediaItem
    @StateObject private var preview: PreviewModel
    @ObservedObject private var catalog: MediaCatalog
    @ObservedObject private var settings: SettingsBox
    @State private var name = ""
    @FocusState private var isNaming: Bool
    @State private var savingPreset = false
    @State private var confirmPreset: EffectPreset?
    init(engine: MediaEngine, item: MediaItem) { self.engine = engine; self.item = item; _preview = StateObject(wrappedValue: PreviewModel(engine, item)); catalog = engine.catalog; settings = engine.settings }
    private func set(_ name: String = "Change media", _ f: @escaping (inout MediaItem) -> Void) { engine.library.change([item.id], name, f) }
    private func bind<T>(_ k: WritableKeyPath<MediaItem, T>) -> Binding<T> { Binding { item[keyPath: k] } set: { v in set { $0[keyPath: k] = v } } }
    private var length: Double { preview.duration ?? catalog.info[item.path]?.duration ?? 0 }
    private var lost: Bool { catalog.isMissing(item) }
    private var plays: Bool { item.kind == .video || item.kind == .audio }

    var body: some View {
        HStack(spacing: 0) {
            VStack(alignment: .leading, spacing: DS.Space.l) {
                HStack {
                    TextField("Name", text: $name).textFieldStyle(.plain).font(DS.display(15)).focused($isNaming).onSubmit { isNaming = false }.accessibilityLabel("Name")
                        .onAppear { name = item.name }.onDisappear(perform: rename).onChange(of: isNaming) { if !isNaming { rename() } }.onChange(of: item.name) { name = item.name }
                        .onReceive(engine.context.willSave) { rename() }.onExitCommand { name = item.name; isNaming = false }
                    if let u = catalog.url(item) { IconButton("folder", "Show in Finder: \(u.lastPathComponent)") { NSWorkspace.shared.activateFileViewerSelecting([u]) } }
                }
                if lost {
                    HStack(alignment: .firstTextBaseline, spacing: DS.Space.l) {
                        VStack(alignment: .leading, spacing: DS.Space.s) {
                            Label("The file is missing.", systemImage: "questionmark.folder").foregroundStyle(DS.bad)
                            Text(verbatim: "It was at \((item.path as NSString).abbreviatingWithTildeInPath)").foregroundStyle(DS.ink3).textSelection(.enabled)
                        }.font(DS.small)
                        Spacer(); Button("Locate…") { engine.locate(item.id) }.buttonStyle(.ds(.outline))
                    }
                }
                if item.kind != .audio, !lost { screen.layoutPriority(1) }
                if plays, !lost { trim; Hairline(); markers.frame(minHeight: 92) } else { Spacer(minLength: 0) }
            }.padding(DS.Space.xl).frame(minWidth: 380, maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
            Hairline(vertical: true)
            ScrollView {
                VStack(alignment: .leading, spacing: DS.Space.xxl) {
                    if item.kind != .audio { picture }
                    if item.kind != .input { behaviour } else { sound }
                    if item.kind != .audio { colour }
                }.padding(DS.Space.xl)
            }.frame(width: 372).toggleStyle(.ds)
        }
        .onChange(of: item) { preview.update(item) }.onAppear { preview.open(); catalog.want(item) }.onDisappear { preview.close() }
    }
    private func rename() { let n = name.trimmingCharacters(in: .whitespacesAndNewlines); if n.isEmpty { name = item.name } else if n != item.name { set("Rename") { $0.name = n } } }

    // MARK: Preview
    private var screen: some View {
        ZStack {
            DS.bg
            if let f = preview.feed { SurfaceView(feed: f) }
            if let e = preview.problem { Text(e).font(DS.small).foregroundStyle(DS.ink3).multilineTextAlignment(.center).padding() }
            if item.kind == .input, preview.feed == nil, preview.problem == nil { Button("Show picture") { preview.openInput() }.buttonStyle(.ds(.outline)).help("Turns this input on for the preview only") }
        }.aspectRatio(16 / 9, contentMode: .fit).dsCard()
    }
    private var trim: some View {
        VStack(spacing: DS.Space.m) {
            Scrubber(label: "Preview position", position: preview.position, duration: length, from: item.inPoint, to: item.outPoint, markers: item.settings.markers, height: 26) { preview.seek($0) }
            HStack(spacing: DS.Space.s) {
                TimeField(title: "Start", value: Binding { item.inPoint } set: { v in set { $0.inPoint = min(max(0, v), max(0, ($0.outPoint ?? length) - 0.1)) } })
                IconButton("arrow.right.to.line.compact", "Start here") { let p = preview.position; set { $0.inPoint = min(p, max(0, ($0.outPoint ?? length) - 0.1)) } }
                Spacer()
                if item.kind == .video { IconButton(preview.playing ? "pause.fill" : "play.fill", preview.playing ? "Pause the preview" : "Play the preview without sound", size: 34) { preview.toggle() } }
                Text(TimeField.format(preview.position)).font(DS.small.monospacedDigit()).foregroundStyle(DS.ink3)
                Spacer()
                IconButton("arrow.left.to.line.compact", "End here") { let p = preview.position; set { $0.outPoint = p >= length - 0.05 ? nil : max(p, $0.inPoint + 0.1) } }
                TimeField(title: "End", value: Binding { item.outPoint ?? length } set: { v in set { $0.outPoint = v >= length - 0.005 ? nil : max(v, $0.inPoint + 0.1) } })
            }
        }
    }
    private var markers: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            HStack { SectionLabel("Markers"); IconButton("plus", "Add a marker at \(TimeField.format(preview.position))", size: 28) { let t = preview.position; set("Add marker") { i in var s = i.settings; s.markers.append(MediaMarker(time: t)); s.markers.sort { $0.time < $1.time }; i.settings = s } } }
            if item.settings.markers.isEmpty { Text("A marker names a moment and can run a command when it is reached.").font(DS.small).foregroundStyle(DS.ink4) }
            ScrollView {
                LazyVStack(spacing: DS.Space.s) {
                    ForEach(item.settings.markers) { m in
                        HStack(spacing: DS.Space.s) {
                            TimeField(title: "Marker time", value: marker(m, \.time))
                            TextField("Name", text: marker(m, \.name)).dsField().frame(minWidth: 80)
                            CommandChoice(context: engine.context, command: marker(m, \.command))
                            IconButton("trash", "Delete marker", size: 28) { set("Delete marker") { i in var s = i.settings; s.markers.removeAll { $0.id == m.id }; if s.markers.isEmpty { i.markers = [] }; i.settings = s } }
                        }
                    }
                }
            }
        }
    }
    private func marker<T>(_ m: MediaMarker, _ k: WritableKeyPath<MediaMarker, T>) -> Binding<T> {
        Binding { m[keyPath: k] } set: { v in set { i in var s = i.settings; if let n = s.markers.firstIndex(where: { $0.id == m.id }) { s.markers[n][keyPath: k] = v }; s.markers.sort { $0.time < $1.time }; i.settings = s } }
    }

    // MARK: Properties
    private var picture: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            SectionLabel("Picture")
            Field("Scaling") { Choice("Scaling", bind(\.scaling), MediaScaling.choices.map { ($0, $0.title) }, look: .smallPill) }
            Field("Flip") { HStack(spacing: 2) {
                IconButton("arrow.left.and.right.righttriangle.left.righttriangle.right", "Flip left and right", active: item.settings.flipHorizontal) { set { $0.settings.flipHorizontal.toggle() } }
                IconButton("arrow.up.and.down.righttriangle.up.righttriangle.down", "Flip upside down", active: item.settings.flipVertical) { set { $0.settings.flipVertical.toggle() } }
            } }
            if item.kind != .input { Field("Shown") { Choice("Shown", bind(\.isForeground), MediaPlace.allCases.map { ($0.isForeground, $0.title) }, look: .smallPill) } }
        }
    }
    private var behaviour: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            SectionLabel("Playback")
            let end = MediaEnd(item), times = item.kind != .image && item.playback == .loop ? item.settings.loopCount : nil
            Field("At the end") { Choice("At the end", current: MediaEnd.now(item), look: .smallPill) { ForEach(MediaEnd.choices(item.kind), id: \.self) { e in Tick(e.title(item), e == end && times == nil) { set { e.apply(to: &$0) } } } } }
            if item.kind == .image, item.playback == .next { Field("Seconds on screen") { NumberField("Seconds on screen", Binding { item.settings.stillDuration ?? 10 } set: { v in set { $0.settings.stillDuration = max(0.5, v) } }, digits: 1, unit: "s", width: 64, size: .small) } }
            if plays, item.playback == .loop {
                ValueSlider(title: "Blend the loop", value: bind(\.settings.softLoop), range: 0...5, neutral: 0, suffix: " s", digits: 1).help("The end dissolves into the start")
                Field("Times") { Choice("Times", bind(\.settings.loopCount), [(nil, "Until cleared")] + [2, 3, 4, 5, 10].map { (n: Int) in (Optional(n), "\(n) times") }, look: .smallPill) }
            }
            if item.kind == .video, times != nil { Toggle("Clear the screen at the end", isOn: bind(\.settings.clearsAtEnd)).frame(minHeight: DS.Height.control).help("The picture or video that was on before comes back") }
            if plays { ValueSlider(title: "Volume", value: bind(\.volume), range: 0...1, neutral: 1, suffix: " %", scale: 100) }
            fadeField("Fade in", \.settings.fadeIn, general: item.kind == .audio ? settings.value.fadeIn : engine.context.live.mediaTransition.duration)
            fadeField("Fade out", \.settings.fadeOut, general: item.kind == .audio ? settings.value.fadeOut : engine.context.live.mediaTransition.duration)
        }
    }
    private func fadeField(_ t: String, _ k: WritableKeyPath<MediaItem, Double?>, general: Double) -> some View {
        Field(t) { HStack(spacing: DS.Space.s) {
            Choice(t, Binding { item[keyPath: k] != nil } set: { own in set { $0[keyPath: k] = own ? general : nil } }, [(false, "General"), (true, "Own")], look: .smallPill)
            if item[keyPath: k] != nil { NumberField(t, Binding { item[keyPath: k] ?? general } set: { v in set { $0[keyPath: k] = min(30, max(0, v)) } }, digits: 1, unit: "s", width: 62, size: .small) }
        } }
    }
    private var sound: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            SectionLabel("Sound")
            Field("Audio input") { Choice("Audio input", bind(\.settings.audioDevice), [(nil, "None")] + engine.devices.audio.map { ($0.id, $0.name) }, look: .smallPill) }
            if item.settings.audioDevice != nil { ValueSlider(title: "Volume", value: bind(\.volume), range: 0...1, neutral: 1, suffix: " %", scale: 100) }
        }.onAppear { engine.devices.reload() }
    }
    private var colour: some View {
        let e = item.settings.effects
        return VStack(alignment: .leading, spacing: DS.Space.m) {
            HStack {
                SectionLabel("Colour")
                Menu {
                    ForEach(EffectPreset.builtIn) { p in Button(p.name) { set { $0.settings.effects = p.effects } } }
                    if !settings.presets.isEmpty { Divider(); ForEach(settings.presets) { p in Button(p.name) { set { $0.settings.effects = p.effects } } } }
                    Divider(); Button("Save as preset…") { savingPreset = true }.disabled(e.isNeutral)
                    if !settings.presets.isEmpty { Menu("Delete preset") { ForEach(settings.presets) { p in Button(p.name) { confirmPreset = p } } } }
                } label: { HStack(spacing: 5) { Text((settings.presets + EffectPreset.builtIn).first { $0.effects == e }?.name ?? "Presets"); Image(systemName: "chevron.down").font(DS.caption).imageScale(.small).foregroundStyle(DS.ink3) }.font(DS.small).foregroundStyle(DS.ink).padding(.horizontal, 10).frame(height: 28).background(DS.raised, in: .capsule).contentShape(.capsule) }
                    .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().accessibilityLabel("Colour presets")
                    .popover(isPresented: $savingPreset) { NamePrompt("Preset name") { n in settings.presets.removeAll { $0.name == n }; settings.presets.append(EffectPreset(name: n, effects: e)) } }
                IconButton("arrow.counterclockwise", "Reset colour", size: 28) { set { $0.settings.effects = MediaEffects() } }.disabled(e.isNeutral)
            }
            ValueSlider(title: "Brightness", value: bind(\.settings.effects.brightness), range: -1...1, neutral: 0, scale: 100)
            ValueSlider(title: "Contrast", value: bind(\.settings.effects.contrast), range: 0...2, neutral: 1, suffix: " %", scale: 100)
            ValueSlider(title: "Saturation", value: bind(\.settings.effects.saturation), range: 0...2, neutral: 1, suffix: " %", scale: 100)
            ValueSlider(title: "Hue", value: bind(\.settings.effects.hue), range: -180...180, neutral: 0, suffix: "°")
            ValueSlider(title: "Blur", value: bind(\.settings.effects.blur), range: 0...1, neutral: 0, suffix: " %", scale: 100)
            HStack(spacing: DS.Space.m) {
                ValueSlider(title: "Tint", value: bind(\.settings.effects.tintAmount), range: 0...1, neutral: 0, suffix: " %", scale: 100)
                ColorPicker("Tint colour", selection: Binding { Color(.sRGB, red: e.tint.r, green: e.tint.g, blue: e.tint.b) } set: { c in if let n = NSColor(c).usingColorSpace(.sRGB) { set { $0.settings.effects.tint = ProColor(n.redComponent, n.greenComponent, n.blueComponent) } } }, supportsOpacity: false).labelsHidden().help("Tint colour")
            }
            ValueSlider(title: "Greyscale", value: bind(\.settings.effects.monochrome), range: 0...1, neutral: 0, suffix: " %", scale: 100)
            ValueSlider(title: "Sepia", value: bind(\.settings.effects.sepia), range: 0...1, neutral: 0, suffix: " %", scale: 100)
            ValueSlider(title: "Vignette", value: bind(\.settings.effects.vignette), range: 0...1, neutral: 0, suffix: " %", scale: 100)
        }.confirmationDialog("Delete the preset “\(confirmPreset?.name ?? "")”?", isPresented: Binding { confirmPreset != nil } set: { if !$0 { confirmPreset = nil } }, presenting: confirmPreset) { p in Button("Delete preset", role: .destructive) { settings.presets.removeAll { $0.id == p.id } } }
    }
}

/// The inspector's own silent player, or a running input.
@MainActor private final class PreviewModel: ObservableObject {
    @Published var position = 0.0
    @Published var playing = false
    @Published var duration: Double?
    @Published var problem: String?
    @Published var feed: SurfaceFeed?
    private let engine: MediaEngine; private var item: MediaItem, player: MediaPlayback?, input: UUID?, timer: Timer?
    init(_ e: MediaEngine, _ i: MediaItem) { engine = e; item = i }
    func open() {
        guard player == nil, input == nil else { return }
        if item.kind == .input { if engine.session(item.id) != nil || item.path == InputSession.patternID { openInput() }; return }
        guard engine.catalog.url(item) != nil else { return }
        var i = item; i.playback = item.playback == .next ? .stop : item.playback
        let p = engine.preview(i); player = p; feed = item.kind == .audio ? nil : p.feed
        p.onChange = { [weak self] in self?.sync() }
        timer = Timer.scheduledTimer(withTimeInterval: 0.05, repeats: true) { [weak self] _ in MainActor.assumeIsolated { self?.sync() } }
    }
    func openInput() { guard input == nil, let s = engine.hold(input: item.id) else { return }; input = item.id; feed = s.feed }
    func close() { timer?.invalidate(); timer = nil; if let p = player { engine.endPreview(p); player = nil }; if let id = input { engine.release(input: id); input = nil }; feed = nil }
    private func sync() {
        guard let p = player else { return }
        if abs(position - p.position) > 0.005 { position = p.position }
        if playing != (p.phase == .playing) { playing = p.phase == .playing }
        if duration != p.duration { duration = p.duration }
        if case .failed(let e) = p.phase, problem != e { problem = e }
    }
    func update(_ i: MediaItem) {
        let moved = i.path != item.path
        item = i
        if moved { close(); problem = nil; open(); return }
        var c = i; c.playback = i.playback == .next ? .stop : i.playback
        player?.update(c)
    }
    func toggle() { guard let p = player else { return }; p.isPlaying ? p.pause() : p.play(); sync() }
    func seek(_ t: Double) { player?.seek(t); position = t }
}

/// Picks one of the commands that make sense at a moment in a file.
struct CommandChoice: View {
    let context: AppContext; @Binding var command: Command?
    var body: some View {
        let w = context.workspace
        Menu {
            Button("Do nothing") { command = nil }; Divider()
            Button("Next slide") { command = .nextSlide }; Button("Previous slide") { command = .previousSlide }
            Menu("Clear") { Button("Everything") { command = .clearAll }; ForEach(OutputLayer.clearable, id: \.self) { l in Button(l.title) { command = .clear(l) } } }
            list("Macro", w.macros.items.map { ($0.name, .macro(id: $0.id, name: $0.name)) })
            list("Look", w.looks.items.map { ($0.name, .look($0.id)) })
            list("Show timer", w.timers.items.map { ($0.name, .showTimer($0.id, on: true)) }); list("Hide timer", w.timers.items.map { ($0.name, .showTimer($0.id, on: false)) })
            list("Start timer", w.timers.items.map { ($0.name, .timer($0.id, .start)) }); list("Stop timer", w.timers.items.map { ($0.name, .timer($0.id, .stop)) })
            list("Show prop", w.props.items.map { ($0.name, .prop($0.id, on: true)) }); list("Hide prop", w.props.items.map { ($0.name, .prop($0.id, on: false)) })
            list("Play", w.media.items.flatMap(\.items).map { i in (i.name, i.kind == .input ? .videoInput(i.id) : i.kind == .audio ? .audio(Self.bare(i)) : .media(Self.bare(i))) })
            Divider(); Button("Start recording") { command = .record(true) }; Button("Stop recording") { command = .record(false) }
        } label: {
            HStack(spacing: 5) { Text(title).lineLimit(1); Image(systemName: "chevron.down").font(DS.caption).imageScale(.small).foregroundStyle(DS.ink3) }.font(DS.small).foregroundStyle(command == nil ? DS.ink3 : DS.ink).padding(.horizontal, 10).frame(height: 28).background(DS.raised, in: .capsule).contentShape(.capsule)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).frame(maxWidth: 170).fixedSize(horizontal: true, vertical: false).accessibilityLabel("Command").accessibilityValue(title)
    }
    @ViewBuilder private func list(_ t: String, _ all: [(String, Command)]) -> some View { if !all.isEmpty { Menu(t) { ForEach(all.indices, id: \.self) { i in Button(all[i].0) { command = all[i].1 } } } } }
    /// Settings stay in the bin; a marker needs only the reference. This also keeps items from nesting into each other.
    private static func bare(_ i: MediaItem) -> MediaItem { var n = MediaItem(name: i.name, path: i.path, kind: i.kind); n.id = i.id; n.isForeground = i.isForeground; return n }
    private var title: String {
        let w = context.workspace
        switch command {
        case nil: return "Do nothing"
        case .nextSlide: return "Next slide"; case .previousSlide: return "Previous slide"; case .clearAll: return "Clear everything"; case .clear(let l): return "Clear \(l.title.lowercased())"
        case .macro(_, let n): return "Macro: \(n)"; case .look(let id): return "Look: \(w.looks.items.first { $0.id == id }?.name ?? "missing")"
        case .timer(let id, let c): return "\(c == .start ? "Start" : c == .stop ? "Stop" : "Reset") \(w.timers.items.first { $0.id == id }?.name ?? "missing timer")"
        case .showTimer(let id, let on): return "\(on ? "Show" : "Hide") \(w.timers.items.first { $0.id == id }?.name ?? "missing timer")"
        case .prop(let id, let on): return "\(on ? "Show" : "Hide") \(w.props.items.first { $0.id == id }?.name ?? "missing prop")"
        case .media(let m), .audio(let m): return "Play \(m.name)"; case .videoInput(let id): return "Show \(w.media.items.flatMap(\.items).first { $0.id == id }?.name ?? "missing input")"
        case .record(let on): return on ? "Start recording" : "Stop recording"
        default: return "Another command"
        }
    }
}
