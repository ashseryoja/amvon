import SwiftUI
import Core
import Render

struct AudioBin: View {
    @ObservedObject var engine: MediaEngine
    @ObservedObject var store: Store<MediaPlaylist>
    @ObservedObject var settings: SettingsBox
    @ObservedObject var catalog: MediaCatalog
    @ObservedObject var lane: TransportLane
    @ObservedObject var outputs: AudioDevices
    @ObservedObject var model: BinModel
    @State private var renaming = false
    @State private var removing = false
    @State private var searching = false
    @State private var target: UUID?
    @FocusState private var focused: Bool
    init(_ e: MediaEngine, _ m: BinModel) { engine = e; store = e.context.workspace.media; settings = e.settings; catalog = e.catalog; lane = e.audio; outputs = e.outputs; model = m }

    private var lists: [MediaPlaylist] { engine.library.playlists(audio: true) }
    private var current: MediaPlaylist? { lists.first { $0.id == model.playlist } ?? lists.first }
    private var items: [MediaItem] { let all = current?.items ?? [], q = model.search.trimmingCharacters(in: .whitespaces); return q.isEmpty || !searching ? all : all.filter { $0.name.localizedStandardContains(q) } }
    var body: some View {
        VStack(spacing: 0) {
            header
            if searching { TextField("Search", text: $model.search).dsField().padding(.horizontal, DS.Space.l).padding(.bottom, DS.Space.m) }
            list
            Hairline()
            footer
        }
        .confirmationDialog("Delete the playlist “\(current?.name ?? "")”?", isPresented: $removing) { Button("Delete playlist", role: .destructive) { if let c = current { engine.library.removePlaylist(c.id) } } } message: { Text("The files stay on disk.") }
        .onAppear { catalog.refresh(store.items.flatMap(\.items)) }
    }
    private var header: some View {
        HStack(spacing: 2) {
            Menu {
                ForEach(lists.filter { $0.folder == nil }) { p in Button(p.name) { model.playlist = p.id } }
                ForEach(Array(Set(lists.compactMap(\.folder))).sorted(), id: \.self) { f in Menu(f) { ForEach(lists.filter { $0.folder == f }) { p in Button(p.name) { model.playlist = p.id } } } }
                Divider()
                Button("New playlist") { model.playlist = engine.library.addPlaylist("Playlist", audio: true); renaming = true }
                if current != nil { Button("Rename…") { renaming = true }; Button("Delete…", role: .destructive) { removing = true } }
            } label: {
                HStack(spacing: DS.Space.s) { Text(current?.name ?? "Audio").font(DS.display(13)).tracking(-0.2).lineLimit(1); Image(systemName: "chevron.down").font(DS.caption).imageScale(.small).foregroundStyle(DS.ink3) }.foregroundStyle(DS.ink).contentShape(.rect)
            }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize(horizontal: false, vertical: true).accessibilityLabel("Audio playlist")
                .popover(isPresented: $renaming) { NamePrompt(title: "Playlist name", name: current?.name ?? "") { n in if let c = current { engine.library.change(playlist: c.id) { $0.name = n } } } }
            Spacer(minLength: DS.Space.m)
            IconButton("magnifyingglass", "Search tracks", active: searching) { searching.toggle(); model.search = "" }
            IconButton("shuffle", "Shuffle", active: current?.shuffles == true) { flip(\.shuffles) }.disabled(current == nil)
            IconButton("repeat", "Repeat the playlist", active: current?.repeats == true) { flip(\.repeats) }.disabled(current == nil)
            IconButton("plus", "Add tracks") { pick() }
        }.padding(.leading, DS.Space.xl).padding(.trailing, DS.Space.m).frame(height: 44)
    }
    private func flip(_ k: WritableKeyPath<MediaPlaylist, Bool?>) { if let c = current { engine.library.change(playlist: c.id) { $0[keyPath: k] = $0[keyPath: k] == true ? nil : true } } }
    private func pick() {
        let p = NSOpenPanel(); p.allowsMultipleSelection = true; p.canChooseDirectories = true; p.allowedContentTypes = [.audio]; p.prompt = "Add"
        if p.runModal() == .OK { engine.add(p.urls, to: current?.id) }
    }
    @ViewBuilder private var list: some View {
        let list = items
        if list.isEmpty {
            Group {
                if searching, !model.search.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: "No track contains “\(model.search)”.") }
                else { EmptyState("music.note.list", "No tracks yet", hint: "Drop audio files or folders here.") { Button("Add tracks") { pick() }.buttonStyle(.ds(.outline)) } }
            }.contentShape(.rect).onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: current?.id, before: nil, target: $target))
        } else {
            ScrollView {
                LazyVStack(spacing: 1) { ForEach(Array(list.enumerated()), id: \.element.id) { n, i in row(i, n + 1, list) } }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
            }.contentShape(.rect).onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: current?.id, before: nil, target: $target))
                .focusable().focusEffectDisabled().focused($focused)
                .onKeyPress(.upArrow) { model.step(-1, in: list); return .handled }.onKeyPress(.downArrow) { model.step(1, in: list); return .handled }
                .onKeyPress(.return) { if let i = list.first(where: { $0.id == model.anchor }) { engine.play(i); return .handled }; return .ignored }
                .onDeleteCommand { remove(model.selection) }
        }
    }
    private func remove(_ ids: Set<UUID>) {
        guard !ids.isEmpty else { return }
        let before = store.items
        engine.library.remove(ids); model.selection = []
        engine.post("Removed \(ids.count) \(ids.count == 1 ? "track" : "tracks"). The files stay on disk.", error: false, button: "Undo") { [store] in store.items = before }
    }
    private func row(_ i: MediaItem, _ n: Int, _ list: [MediaItem]) -> some View {
        let on = lane.item?.id == i.id
        return TrackRow(item: i, number: n, state: on ? lane.isPlaying ? .playing : .paused : nil, queue: on ? nil : engine.upNext.firstIndex(of: i.id), info: catalog.info[i.path], showsMode: true, isSelected: model.selection.contains(i.id) || on, isTarget: target == i.id)
            .onTapGesture { focused = true; if model.click(i, in: list, NSEvent.modifierFlags) { engine.play(i) } }
            .contextMenu { ItemMenu(engine: engine, item: i, ids: model.targets(i), playlists: lists) { remove(model.targets(i)) } }
            .onDrag { MediaDrag.provider(i, moving: model.selection, file: catalog.url(i)) }
            .onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: current?.id, before: i.id, target: $target))
            .accessibilityElement(children: .combine).accessibilityLabel(i.name).accessibilityAddTraits(.isButton).accessibilityAction { engine.play(i) }.onAppear { catalog.want(i) }
    }
    private var footer: some View {
        VStack(spacing: DS.Space.s) {
            MasterVolume(settings: settings)
            HStack(spacing: DS.Space.s) {
                DeviceChoice(settings: settings, outputs: outputs).layoutPriority(-1)
                Spacer(minLength: 0)
                Text("Crossfade").font(DS.caption).foregroundStyle(DS.ink3)
                NumberField("Crossfade in seconds", Binding { settings.value.crossfade } set: { settings.value.crossfade = min(30, max(0, $0)) }, digits: 1, unit: "s", width: 62, size: .small)
            }
        }.padding(.horizontal, DS.Space.l).padding(.vertical, DS.Space.m)
    }
}
struct DeviceChoice: View {
    @ObservedObject var settings: SettingsBox; @ObservedObject var outputs: AudioDevices
    var body: some View {
        let gone = settings.value.outputDevice.map { d in !outputs.outputs.contains { $0.id == d } } ?? false
        Choice("Audio output", $settings.value.outputDevice, [(nil, "System output")] + outputs.outputs.map { ($0.id, $0.name) } + (gone ? [(settings.value.outputDevice, "Disconnected device")] : []), look: .smallPill)
    }
}
/// The volume of everything this app plays.
struct MasterVolume: View {
    @ObservedObject var settings: SettingsBox
    var body: some View {
        HStack(spacing: DS.Space.m) {
            Image(systemName: settings.value.masterVolume == 0 ? "speaker.slash" : "speaker.wave.2").font(DS.body).foregroundStyle(DS.ink3).frame(width: 18)
            SlimSlider("Master volume", value: $settings.value.masterVolume).help("Master volume for media and audio")
            Text("\(Int((settings.value.masterVolume * 100).rounded())) %").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink3).frame(width: 40, alignment: .trailing)
        }
    }
}
/// A track in a list: its number, or what it is doing, its name and how long it plays.
struct TrackRow: View {
    enum State { case playing, paused }
    let item: MediaItem, number: Int, state: State?; var queue: Int?; let info: MediaCatalog.Info?; var showsMode = false; let isSelected: Bool, isTarget: Bool
    var body: some View {
        HStack(spacing: DS.Space.m) {
            Group {
                if let state { Image(systemName: state == .playing ? "speaker.wave.2.fill" : "pause.fill").font(DS.caption).foregroundStyle(DS.ink) }
                else if let queue { Text("+\(queue + 1)").font(DS.caption).foregroundStyle(DS.ink).help("Plays after the current track") }
                else { Text("\(number)").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink4) }
            }.frame(width: 20)
            Text(item.name).lineLimit(1).truncationMode(.middle).foregroundStyle(state != nil ? DS.ink : DS.ink2)
            Spacer(minLength: 0)
            if let p = info?.problem { Image(systemName: "exclamationmark.triangle").font(DS.caption).foregroundStyle(DS.bad).help(p.text) }
            if showsMode, item.playback != .next { Image(systemName: item.playback == .loop ? "repeat.1" : item.playback.symbol).font(DS.caption).foregroundStyle(DS.ink4).help(item.playback.title) }
            Text(clockText(info?.duration.map { item.playingTime(of: $0) })).font(DS.small.monospacedDigit()).foregroundStyle(DS.ink3)
        }.dsRow(selected: isSelected).overlay(alignment: .top) { if isTarget { Capsule().fill(DS.ink).frame(height: 2) } }
    }
}
