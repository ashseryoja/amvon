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
    @State private var naming: Naming?
    @State private var removing: MediaPlaylist?
    @State private var searching = false
    init(_ e: MediaEngine, _ m: BinModel) { engine = e; store = e.context.workspace.media; settings = e.settings; catalog = e.catalog; lane = e.audio; outputs = e.outputs; model = m }

    private var lists: [MediaPlaylist] { engine.library.playlists(audio: true) }
    private var current: MediaPlaylist? { lists.first { $0.id == model.playlist } ?? lists.first }
    private var items: [MediaItem] { let all = current?.items ?? [], wanted = SearchText(model.search); return wanted.isEmpty ? all : all.filter { wanted.matches($0.name) } }
    var body: some View {
        VStack(spacing: 0) {
            header
            if searching || !model.search.isEmpty {
                SearchField("Search tracks", text: $model.search, typesAtOnce: true, move: { _ in find() }, submit: find) { searching = false }.padding(.horizontal, DS.Space.l).padding(.bottom, DS.Space.m)
            }
            list(items)
            Hairline()
            footer
        }
        .asksToDelete($removing, engine) { if current?.id == $0 { model.open(nil) } }
        .onAppear { catalog.refresh(store.items.flatMap(\.items)) }
    }
    private var header: some View {
        HStack(spacing: 2) {
            Menu {
                ForEach(lists.filter { $0.folder == nil }) { place($0) }
                ForEach(engine.library.folders(audio: true), id: \.self) { f in Menu(f) { ForEach(lists.filter { $0.folder == f }) { place($0) } } }
                Divider()
                Button("New playlist…") { naming = .new }
                if let c = current { Button("Rename…") { naming = .playlist(c.id) }; Button("Delete…", role: .destructive) { removing = c } }
            } label: {
                HStack(spacing: DS.Space.s) { Text(current?.name ?? "Audio").font(DS.display(13)).tracking(-0.2).lineLimit(1); Image(systemName: "chevron.down").font(DS.caption).imageScale(.small).foregroundStyle(DS.ink3) }.foregroundStyle(DS.ink).contentShape(.rect)
            }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize(horizontal: false, vertical: true).accessibilityLabel("Audio playlist")
                .namePopover($naming, .new, "New playlist", action: "Create") { model.open(engine.library.addPlaylist($0, audio: true)) }
                .background { if let c = current { Color.clear.namePopover($naming, .playlist(c.id), "Playlist name", name: c.name) { n in engine.library.change(playlist: c.id, "Rename playlist") { $0.name = n } } } }
            Spacer(minLength: DS.Space.m)
            IconButton("magnifyingglass", "Search tracks", active: searching) { searching.toggle(); model.search = ""; if !searching { ListKeys.giveBack() } }
            IconButton("shuffle", "Shuffle", active: current?.shuffles == true) { flip(\.shuffles) }.disabled(current == nil)
            IconButton("repeat", "Repeat the playlist", active: current?.repeats == true) { flip(\.repeats) }.disabled(current == nil)
            IconButton("plus", "Add tracks") { pick() }
        }.padding(.leading, DS.Space.xl).padding(.trailing, DS.Space.m).frame(height: 44)
    }
    private func place(_ p: MediaPlaylist) -> some View { Tick(p.name, p.id == current?.id) { searching = false; model.open(p.id) } }
    private func find() { if let i = items.first { model.choose(i.id); model.keys.take() } }
    private func flip(_ k: WritableKeyPath<MediaPlaylist, Bool?>) { if let c = current { engine.library.change(playlist: c.id) { $0[keyPath: k] = $0[keyPath: k] == true ? nil : true } } }
    private func pick() {
        engine.add(MediaItem.choose([.audio], many: true, folders: true), to: current?.id)
    }
    @ViewBuilder private func list(_ list: [MediaItem]) -> some View {
        if list.isEmpty {
            Group {
                if !model.search.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: "No track contains “\(model.search)”.") }
                else { EmptyState("music.note.list", "No tracks yet", hint: "Drop audio files or folders here.") { Button("Add tracks") { pick() }.buttonStyle(.ds(.outline)) } }
            }.contentShape(.rect).takesMedia(engine, current?.id)
        } else {
            let ids = list.map(\.id)
            BinList(engine, model, list, playlist: current?.id, play: engine.play) {
                LazyVStack(spacing: 1) { ForEach(Array(list.enumerated()), id: \.element.id) { n, i in row(i, n + 1, list, ids) } }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
            }
        }
    }
    private func row(_ i: MediaItem, _ n: Int, _ list: [MediaItem], _ ids: [UUID]) -> some View {
        let on = lane.item?.id == i.id
        return TrackRow(item: i, number: n, state: on ? lane.isPlaying ? .playing : .paused : nil, queue: on ? nil : engine.upNext.firstIndex(of: i.id), info: catalog.info[i.path], showsMode: true, isSelected: model.selection.contains(i.id) || on)
            .onTapGesture { if model.click(i, in: list, NSEvent.modifierFlags) { engine.play(i) } }
            .contextMenu { ItemMenu(engine, i, model.targets(i), lists) }
            .onDrag { MediaDrag.provider(i, moving: model.selection, file: catalog.url(i)) }
            .takesMedia(engine, current?.id, at: i.id, among: ids, gap: 1)
            .accessibilityElement(children: .combine).accessibilityLabel(i.name).accessibilityAddTraits(.isButton).accessibilityAction { engine.play(i) }.onAppear { catalog.want(i) }.id(i.id)
    }
    private var footer: some View {
        VStack(spacing: DS.Space.s) {
            MasterVolume(settings: settings)
            HStack(spacing: DS.Space.s) {
                DeviceChoice(settings: settings, outputs: outputs).layoutPriority(-1)
                Spacer(minLength: 0)
                Text("Crossfade").font(DS.caption).foregroundStyle(DS.ink3).lineLimit(1).fixedSize()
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
    let item: MediaItem, number: Int, state: State?; var queue: Int?; let info: MediaCatalog.Info?; var showsMode = false; let isSelected: Bool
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
            if showsMode, item.playback != .next { Image(systemName: item.playback == .loop ? "repeat.1" : item.playback.symbol).font(DS.caption).foregroundStyle(DS.ink4).help(MediaEnd.now(item)) }
            Text(clockText(info?.duration.map { item.playingTime(of: $0) })).font(DS.small.monospacedDigit()).foregroundStyle(DS.ink3)
        }.dsRow(selected: isSelected)
    }
}
