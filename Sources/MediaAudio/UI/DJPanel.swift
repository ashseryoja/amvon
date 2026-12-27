import SwiftUI
import UniformTypeIdentifiers
import Core
import Render

/// What the DJ panel shows, and what its menus do.
@MainActor final class DJModel: ObservableObject {
    let engine: MediaEngine, keys: DJKeys, bin = BinModel()
    /// The playlist whose tracks are open, and whether its rules are shown instead.
    @Published var open: UUID?
    @Published var showsRules = false
    init(_ e: MediaEngine) { engine = e; keys = DJKeys(e) }

    @discardableResult func add(_ name: String, _ ending: DJRules.Ending) -> UUID {
        var r = DJRules(ending); r.shortcut = keys.free()
        return engine.library.addDJ(name, r)
    }
    func show(_ id: UUID?) { open = id; showsRules = false; bin.selection = []; bin.anchor = nil }
    func remove(_ id: UUID) {
        let store = engine.context.workspace.media, before = store.items, name = before.first { $0.id == id }?.name ?? ""
        if open == id { show(nil) }
        engine.library.removePlaylist(id)
        engine.post("Deleted “\(name)”. The files stay on disk.", error: false, button: "Undo") { store.items = before }
    }
    func pickTracks(for id: UUID) {
        let p = NSOpenPanel(); p.allowsMultipleSelection = true; p.canChooseDirectories = true; p.allowedContentTypes = [.audio]; p.prompt = "Add"
        if p.runModal() == .OK { engine.add(p.urls, to: id) }
    }
    func pickQLab() {
        let p = NSOpenPanel(); p.allowedContentTypes = ["qlab5", "qlab4"].compactMap { UTType(filenameExtension: $0) }; p.message = "Choose a QLab workspace. It is only read, and the music stays where it is."; p.prompt = "Import"
        if p.runModal() == .OK, let u = p.url { Task { await importQLab(u) } }
    }
    /// Brings in the playlists of a QLab workspace. Each gets a key of its own when it had none.
    func importQLab(_ url: URL) async {
        do {
            let lists = try await Task.detached(priority: .userInitiated) { try QLabFile.read(url) }.value
            for l in lists {
                var r = l.rules, items = l.items
                if let s = r.shortcut, keys.user(of: s) != nil { r.shortcut = nil }
                r.shortcut = r.shortcut ?? keys.free()
                if engine.context.workspace.copiesMedia {
                    let folder = engine.context.workspace.mediaURL
                    for i in items.indices { let from = URL(fileURLWithPath: items[i].path); if let to = try? await Task.detached(operation: { try Workspace.copy(from, into: folder) }).value { items[i].path = to.path } }
                }
                engine.library.addDJ(l.name, r, shuffles: l.shuffles, repeats: l.repeats, items: items)
            }
            let n = lists.reduce(0) { $0 + $1.items.count }
            show(nil)
            engine.post("Added \(lists.count) \(lists.count == 1 ? "playlist" : "playlists") with \(n) \(n == 1 ? "track" : "tracks") from QLab.", error: false)
        } catch { engine.post(error.localizedDescription) }
    }
}

extension DJRules.Ending {
    var title: String { switch self { case .next: "Play the next one"; case .back: "Bring back the music before"; case .stop: "Stop" } }
    var symbol: String { switch self { case .next: "infinity"; case .back: "arrow.uturn.backward"; case .stop: "arrow.right.to.line" } }
    /// What such a playlist is for, when adding one.
    var use: String { switch self { case .next: "Background"; case .back: "Entrance"; case .stop: "Single tracks" } }
    var explanation: String { switch self { case .next: "Plays on by itself, track after track"; case .back: "One track, then back to the music"; case .stop: "One track, then silence" } }
}

struct DJPanel: View {
    let engine: MediaEngine
    @ObservedObject var model: DJModel
    @ObservedObject var store: Store<MediaPlaylist>
    init(_ m: DJModel) { model = m; engine = m.engine; store = m.engine.context.workspace.media }
    var body: some View {
        VStack(spacing: 0) {
            if let p = store.items.first(where: { $0.id == model.open && $0.dj != nil }) { DJPage(model, p) } else { DJPads(model, engine.library.djPlaylists) }
            DJNotice(engine: engine)
            Hairline()
            MasterVolume(settings: engine.settings).padding(.horizontal, DS.Space.l).padding(.vertical, DS.Space.m)
        }.onAppear { engine.catalog.refresh(engine.library.djPlaylists.flatMap(\.items)) }
    }
}
private struct DJNotice: View {
    @ObservedObject var engine: MediaEngine
    var body: some View { if engine.notice != nil { Hairline(); NoticeBar(engine: engine) } }
}

// MARK: All playlists
struct DJPads: View {
    let model: DJModel, engine: MediaEngine, lists: [MediaPlaylist]
    @ObservedObject var lane: TransportLane
    @State private var isAdding = false
    @State private var showsKeys = false
    @State private var target: UUID?
    init(_ m: DJModel, _ l: [MediaPlaylist]) { model = m; engine = m.engine; lists = l; lane = m.engine.audio }
    var body: some View {
        VStack(spacing: 0) {
            PanelHeader("DJ") {
                if !lists.isEmpty {
                    IconButton("forward.end", tip("Next track", .next)) { model.keys.perform(.next) }.disabled(lane.item == nil)
                    IconButton("stop", tip("Fade out", .stop)) { model.keys.perform(.stop) }.disabled(lane.item == nil)
                    IconButton("keyboard", "All shortcuts") { showsKeys = true }.popover(isPresented: $showsKeys, arrowEdge: .bottom) { DJShortcuts(model: model, settings: engine.settings, store: engine.context.workspace.media) }
                }
                PlusMenu("Add a playlist") { Button("New playlist…") { isAdding = true }; Button("Import from QLab…") { model.pickQLab() } }
                    .popover(isPresented: $isAdding, arrowEdge: .bottom) { NewDJPlaylist(model: model) { isAdding = false } }
            }
            if lists.isEmpty {
                EmptyState("headphones", "No playlists yet", hint: "One key starts a playlist. An entrance ends, and the music before goes on.") {
                    Button("New playlist") { isAdding = true }.buttonStyle(.ds(.primary)); Button("From QLab…") { model.pickQLab() }.buttonStyle(.ds(.outline))
                }
            } else {
                ScrollView {
                    LazyVStack(spacing: DS.Space.m) {
                        ForEach(lists) { p in
                            DJPad(model, p).overlay { if target == p.id { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line3) } }
                                .onDrag { MediaDrag.dragged = []; return NSItemProvider(object: p.id.uuidString as NSString) }
                                .onDrop(of: MediaDrag.types + [.plainText], delegate: PlaylistDrop(engine: engine, playlist: p.id, target: $target))
                        }
                    }.padding(DS.Space.m)
                }
            }
        }
    }
    private func tip(_ t: String, _ a: DJKeys.Action) -> String { engine.settings.value.djKeys[a.rawValue].map { "\(t) (\($0.title))" } ?? t }
}

/// One playlist as a large button. A click does the same as its shortcut.
struct DJPad: View {
    let model: DJModel, engine: MediaEngine, list: MediaPlaylist, rules: DJRules
    @ObservedObject var dj: DJ
    @ObservedObject var catalog: MediaCatalog
    init(_ m: DJModel, _ p: MediaPlaylist) { model = m; engine = m.engine; list = p; rules = p.dj ?? DJRules(); dj = m.engine.dj; catalog = m.engine.catalog }
    var body: some View {
        let on = dj.current == list.id, waits = dj.held?.playlist == list.id
        ZStack {
            Button { engine.context.commands.run(.playlist(list.id, .press)) } label: { Color.clear.contentShape(.rect) }.buttonStyle(.plain)
                .help(on ? rules.again == .another ? "Play another track" : rules.ending == .back ? "Bring back the music before" : "Fade out" : waits ? "Go on with “\(list.name)” now" : "Play “\(list.name)”")
                .accessibilityLabel(list.name).accessibilityValue(on ? "Playing" : waits ? "Waiting" : "")
            HStack(spacing: DS.Space.l) {
                Image(systemName: waits ? "pause" : rules.ending.symbol).font(DS.title).foregroundStyle(on || waits ? DS.ink : DS.ink3).frame(width: 18).allowsHitTesting(false)
                VStack(alignment: .leading, spacing: 3) {
                    Text(list.name).font(DS.strong).lineLimit(1)
                    if on { DJNow(lane: engine.audio) } else { Text(waits ? "Goes on from \(elapsedText((dj.held?.playback.position ?? 0) - (dj.held?.playback.inPoint ?? 0)))" : detail).font(DS.small).foregroundStyle(waits ? DS.ink2 : DS.ink3).lineLimit(1) }
                }.frame(maxWidth: .infinity, alignment: .leading).allowsHitTesting(false)
                if missing > 0 { Image(systemName: "exclamationmark.triangle").font(DS.caption).foregroundStyle(DS.bad).help("\(missing) \(missing == 1 ? "file was" : "files were") not found") }
                if let k = rules.shortcut { Text(k.title).font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink2).padding(.horizontal, 7).frame(height: DS.Height.chip).background(DS.raised, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).allowsHitTesting(false) }
                IconButton("chevron.right", "Tracks and rules of “\(list.name)”", size: 28) { model.show(list.id) }
            }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.m).padding(.vertical, DS.Space.l)
        }.fixedSize(horizontal: false, vertical: true)
            .overlay(alignment: .bottom) { if on { DJProgress(clock: engine.audio.clock, lane: engine.audio) } }
            .dsCard(live: on).contentShape(.rect)
            .contextMenu {
                Button(on ? "Play another track" : "Play") { engine.context.commands.run(.playlist(list.id, .play)) }
                Button("Open") { model.show(list.id) }; Button("Rules…") { model.show(list.id); model.showsRules = true }
                Divider(); Button("Delete", role: .destructive) { model.remove(list.id) }
            }
    }
    private var missing: Int { list.items.count { catalog.info[$0.path]?.problem != nil } }
    private var detail: String { list.items.isEmpty ? "No tracks yet" : "\(list.items.count) \(list.items.count == 1 ? "track" : "tracks")\(list.shuffles == true && list.items.count > 1 ? ", at random" : "")" }
}
/// The track of a playing pad and the time it still has.
private struct DJNow: View {
    @ObservedObject var lane: TransportLane
    var body: some View {
        HStack(spacing: DS.Space.m) {
            Text(lane.item?.name ?? "").lineLimit(1).truncationMode(.middle)
            Spacer(minLength: 0)
            if lane.phase == .paused { Text("Paused") } else { DJLeft(clock: lane.clock, lane: lane) }
        }.font(DS.small).foregroundStyle(DS.ink2)
    }
}
private struct DJLeft: View {
    @ObservedObject var clock: LaneClock
    let lane: TransportLane
    var body: some View { Text("−" + clockText(lane.remaining)).monospacedDigit().fixedSize() }
}
private struct DJProgress: View {
    @ObservedObject var clock: LaneClock
    let lane: TransportLane
    var body: some View {
        let from = lane.item?.inPoint ?? 0, t = lane.end > from ? min(1, max(0, (clock.position - from) / (lane.end - from))) : 0
        Rectangle().fill(DS.ink).frame(height: 2).scaleEffect(x: t, anchor: .leading).padding(.horizontal, DS.Space.l).padding(.bottom, 5).allowsHitTesting(false).accessibilityHidden(true)
    }
}

struct NewDJPlaylist: View {
    let model: DJModel, done: () -> Void
    @State private var name = ""
    @State private var ending: DJRules.Ending
    init(model: DJModel, done: @escaping () -> Void) {
        self.model = model; self.done = done
        // After the background music, an entrance is what is usually missing.
        let has = Set(model.engine.library.djPlaylists.compactMap { $0.dj?.ending })
        _ending = State(initialValue: has.contains(.next) && !has.contains(.back) ? .back : .next)
    }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Text("New playlist").font(DS.title)
            TextField(ending.use, text: $name).dsField().onSubmit(add).accessibilityLabel("Name")
            VStack(spacing: 2) { ForEach(DJRules.Ending.allCases, id: \.self) { e in EndingRow(ending: e, isChosen: e == ending, title: e.explanation) { ending = e } } }
            HStack(spacing: DS.Space.m) { Spacer(); Button("Cancel", action: done).buttonStyle(.ds()).keyboardShortcut(.cancelAction); Button("Add", action: add).buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction) }.padding(.top, DS.Space.xs)
        }.padding(DS.Space.l).frame(width: 340).background(DS.panel).foregroundStyle(DS.ink)
    }
    private func add() {
        let n = name.trimmingCharacters(in: .whitespacesAndNewlines)
        model.show(model.add(n.isEmpty ? ending.use : n, ending)); done()
    }
}
private struct EndingRow: View {
    let ending: DJRules.Ending, isChosen: Bool, title: String, choose: () -> Void
    var body: some View {
        Button(action: choose) {
            HStack(spacing: DS.Space.m) {
                Image(systemName: ending.symbol).font(DS.small).foregroundStyle(isChosen ? DS.ink : DS.ink3).frame(width: 18)
                Text(title).lineLimit(2).multilineTextAlignment(.leading).fixedSize(horizontal: false, vertical: true); Spacer(minLength: 0)
                if isChosen { Image(systemName: "checkmark").font(DS.caption) }
            }.dsRow(selected: isChosen)
        }.buttonStyle(.plain).accessibilityAddTraits(isChosen ? .isSelected : [])
    }
}
/// Every shortcut of the panel in one place.
struct DJShortcuts: View {
    let model: DJModel
    @ObservedObject var settings: SettingsBox
    @ObservedObject var store: Store<MediaPlaylist>
    var body: some View {
        let library = model.engine.library, lists = library.djPlaylists
        VStack(alignment: .leading, spacing: DS.Space.s) {
            Text("Shortcuts").font(DS.title).padding(.bottom, DS.Space.xs)
            ScrollView {
                VStack(spacing: DS.Space.s) {
                    ForEach(lists) { p in Field(p.name) { field(p.id.uuidString, Binding { p.dj?.shortcut } set: { k in library.change(playlist: p.id) { $0.dj?.shortcut = k } }) } }
                    if !lists.isEmpty { Hairline().padding(.vertical, DS.Space.xs) }
                    ForEach(DJKeys.Action.allCases, id: \.self) { a in Field(a.title) { field(a.rawValue, Binding { settings.value.djKeys[a.rawValue] } set: { settings.value.djKeys[a.rawValue] = $0 }) } }
                }
            }.frame(maxHeight: 420).fixedSize(horizontal: false, vertical: true)
        }.padding(DS.Space.l).frame(width: 340).background(DS.panel).foregroundStyle(DS.ink)
    }
    private func field(_ id: String, _ b: Binding<KeyShortcut?>) -> some View { ShortcutField(b) { model.keys.user(of: $0, except: id) } }
}

// MARK: One playlist
struct DJPage: View {
    let engine: MediaEngine, list: MediaPlaylist
    @ObservedObject var model: DJModel
    @State private var renaming = false
    init(_ m: DJModel, _ p: MediaPlaylist) { model = m; engine = m.engine; list = p }
    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: 2) {
                IconButton("chevron.left", "All playlists") { model.show(nil) }
                Button { renaming = true } label: { Text(list.name).font(DS.display(13)).tracking(-0.2).lineLimit(1).foregroundStyle(DS.ink).contentShape(.rect) }.buttonStyle(.plain).help("Rename").accessibilityHint("Rename")
                    .popover(isPresented: $renaming) { NamePrompt(title: "Playlist name", name: list.name) { n in engine.library.change(playlist: list.id) { $0.name = n } } }
                Spacer(minLength: DS.Space.m)
                IconButton("slider.horizontal.3", "Rules for the whole playlist", active: model.showsRules) { model.showsRules.toggle() }
                AddTracksMenu(model: model, list: list)
            }.padding(.leading, DS.Space.m).padding(.trailing, DS.Space.m).frame(height: 44)
            if model.showsRules { DJRulesForm(model: model, list: list) } else { DJTracks(model, list) }
        }
    }
}
private struct AddTracksMenu: View {
    let model: DJModel, list: MediaPlaylist
    var body: some View {
        let lib = model.engine.library, sources = lib.playlists(audio: true).filter { !$0.items.isEmpty }
        if sources.isEmpty { IconButton("plus", "Add tracks") { model.pickTracks(for: list.id) } } else {
            PlusMenu("Add tracks") {
                Button("Add files…") { model.pickTracks(for: list.id) }
                Menu("Copy from Audio") { ForEach(sources) { s in Button("\(s.name) (\(s.items.count))") { lib.change(playlist: list.id) { $0.items += s.items.map { var i = $0; i.id = UUID(); return i } } } } }
            }
        }
    }
}
struct DJTracks: View {
    let model: DJModel, engine: MediaEngine, list: MediaPlaylist
    @ObservedObject var bin: BinModel
    @ObservedObject var dj: DJ
    @ObservedObject var lane: TransportLane
    @ObservedObject var catalog: MediaCatalog
    @State private var target: UUID?
    @FocusState private var focused: Bool
    init(_ m: DJModel, _ p: MediaPlaylist) { model = m; engine = m.engine; list = p; bin = m.bin; dj = m.engine.dj; lane = m.engine.audio; catalog = m.engine.catalog }
    var body: some View {
        let items = list.items
        if items.isEmpty {
            EmptyState("music.note.list", "No tracks yet", hint: "Drop audio files or folders here.") { Button("Add tracks") { model.pickTracks(for: list.id) }.buttonStyle(.ds(.outline)) }
                .contentShape(.rect).onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: list.id, before: nil, target: $target))
        } else {
            ScrollView {
                LazyVStack(spacing: 1) { ForEach(Array(items.enumerated()), id: \.element.id) { n, i in row(i, n + 1, items) } }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
            }.contentShape(.rect).onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: list.id, before: nil, target: $target))
                .focusable().focusEffectDisabled().focused($focused)
                .onKeyPress(.upArrow) { bin.step(-1, in: items); return .handled }.onKeyPress(.downArrow) { bin.step(1, in: items); return .handled }
                .onKeyPress(.return) { guard let a = bin.anchor, items.contains(where: { $0.id == a }) else { return .ignored }; engine.dj.start(list.id, track: a); return .handled }
                .onDeleteCommand { remove(bin.selection) }
        }
    }
    private func row(_ i: MediaItem, _ n: Int, _ items: [MediaItem]) -> some View {
        let on = lane.item?.id == i.id, waits = dj.held?.playback.item.id == i.id
        return TrackRow(item: i, number: n, state: on ? lane.isPlaying ? .playing : .paused : waits ? .paused : nil, info: catalog.info[i.path], isSelected: bin.selection.contains(i.id) || on, isTarget: target == i.id)
            .onTapGesture { focused = true; if bin.click(i, in: items, NSEvent.modifierFlags) { engine.dj.start(list.id, track: i.id) } }
            .contextMenu {
                Button("Play") { engine.dj.start(list.id, track: i.id) }
                Button("Edit…") { engine.inspect(i.id) }
                Divider()
                Button(catalog.isMissing(i) ? "Locate file…" : "Replace file…") { engine.locate(i.id) }
                if let u = catalog.url(i) { Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([u]) } }
                let others = engine.library.djPlaylists.filter { $0.id != list.id }
                if !others.isEmpty { Menu("Move to") { ForEach(others) { p in Button(p.name) { engine.library.move(bin.targets(i), to: p.id) } } } }
                Divider(); Button("Remove from playlist", role: .destructive) { remove(bin.targets(i)) }
            }
            .onDrag { MediaDrag.provider(i, moving: bin.selection, file: catalog.url(i)) }
            .onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: list.id, before: i.id, target: $target))
            .accessibilityElement(children: .combine).accessibilityLabel(i.name).accessibilityAddTraits(.isButton).accessibilityAction { engine.dj.start(list.id, track: i.id) }.onAppear { catalog.want(i) }
    }
    private func remove(_ ids: Set<UUID>) {
        guard !ids.isEmpty else { return }
        let store = engine.context.workspace.media, before = store.items
        engine.library.remove(ids); bin.selection = []
        engine.post("Removed \(ids.count) \(ids.count == 1 ? "track" : "tracks"). The files stay on disk.", error: false, button: "Undo") { store.items = before }
    }
}

/// One set of rules for every track of the playlist.
struct DJRulesForm: View {
    let model: DJModel, list: MediaPlaylist
    private var library: MediaLibrary { model.engine.library }
    private func rule<T>(_ k: WritableKeyPath<DJRules, T>) -> Binding<T> {
        Binding { (library.all.first { $0.id == list.id }?.dj ?? DJRules())[keyPath: k] } set: { v in library.change(playlist: list.id) { $0.dj?[keyPath: k] = v } }
    }
    private func flag(_ k: WritableKeyPath<MediaPlaylist, Bool?>) -> Binding<Bool> { Binding { list[keyPath: k] == true } set: { v in library.change(playlist: list.id) { $0[keyPath: k] = v ? true : nil } } }
    var body: some View {
        let r = list.dj ?? DJRules(), runsOn = r.ending == .next
        ScrollView {
            VStack(alignment: .leading, spacing: DS.Space.s) {
                SectionLabel("When a track ends")
                VStack(spacing: 2) { ForEach(DJRules.Ending.allCases, id: \.self) { e in EndingRow(ending: e, isChosen: e == r.ending, title: e.title) { rule(\.ending).wrappedValue = e } } }.padding(.horizontal, -DS.Space.m)
                SectionLabel("Tracks").padding(.top, DS.Space.m)
                Toggle("In random order", isOn: flag(\.shuffles)).toggleStyle(.ds).frame(minHeight: DS.Height.control)
                if runsOn {
                    Toggle("Start over after the last one", isOn: flag(\.repeats)).toggleStyle(.ds).frame(minHeight: DS.Height.control)
                    Toggle("Go on where it was left", isOn: rule(\.resumes)).toggleStyle(.ds).frame(minHeight: DS.Height.control).help("Started again, it continues the track it was left in")
                }
                Toggle("Only the start of each track", isOn: Binding { r.longest != nil } set: { rule(\.longest).wrappedValue = $0 ? 20 : nil }).toggleStyle(.ds).frame(minHeight: DS.Height.control)
                if let s = r.longest { Field("Length") { seconds("Seconds to play of each track", Binding { s } set: { rule(\.longest).wrappedValue = $0 }, 1...3600) } }
                SectionLabel("Sound").padding(.top, DS.Space.m)
                HStack(spacing: DS.Space.l) {
                    Text("Volume").font(DS.body).foregroundStyle(DS.ink2); SlimSlider("Volume of the playlist", value: rule(\.volume))
                    NumberField("Volume of the playlist in percent", value: Binding { r.volume * 100 } set: { rule(\.volume).wrappedValue = min(1, max(0, $0 / 100)) }, suffix: " %")
                }.frame(minHeight: DS.Height.control)
                Field(runsOn ? "Fade in and out" : r.ending == .back ? "Crossfade there and back" : "Fade of the music before") { seconds("Fade in seconds", rule(\.fade), 0...30) }
                    .help(r.ending == .back ? "The music before fades out when a track starts, and comes back while the track fades away" : "")
                if runsOn { Field("Crossfade between tracks") { seconds("Crossfade in seconds", rule(\.crossfade), 0...30) } }
                SectionLabel("Shortcut").padding(.top, DS.Space.m)
                Field("Key") { ShortcutField(rule(\.shortcut)) { model.keys.user(of: $0, except: list.id.uuidString) } }
                Field("Pressed again") { Choice("Pressed again", rule(\.again), [(.end, r.ending == .back ? "Music before" : "Fade out"), (.another, "Another track")]) }
                Button("Delete playlist") { model.remove(list.id) }.buttonStyle(.ds(.danger)).padding(.top, DS.Space.l).padding(.leading, -14)
            }.padding(.horizontal, DS.Space.xl).padding(.vertical, DS.Space.m)
        }
    }
    private func seconds(_ label: String, _ b: Binding<Double>, _ range: ClosedRange<Double>) -> some View {
        NumberField(label, value: Binding { b.wrappedValue } set: { b.wrappedValue = min(range.upperBound, max(range.lowerBound, $0)) }, digits: 1, suffix: " s")
    }
}
/// A plus that offers more than one way to add something.
struct PlusMenu<Items: View>: View {
    let label: String, items: Items
    @State private var hovering = false
    init(_ l: String, @ViewBuilder items: () -> Items) { label = l; self.items = items() }
    var body: some View {
        Menu { items } label: {
            Image(systemName: "plus").font(DS.body).foregroundStyle(hovering ? DS.ink : DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).background(hovering ? DS.pressed : .clear, in: .circle).contentShape(.circle)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help(label).accessibilityLabel(label).onHover { hovering = $0 }
    }
}
