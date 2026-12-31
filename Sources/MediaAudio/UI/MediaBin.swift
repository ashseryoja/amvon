import SwiftUI
import UniformTypeIdentifiers
import Core
import Render

struct MediaBin: View {
    @ObservedObject var engine: MediaEngine
    @ObservedObject var store: Store<MediaPlaylist>
    @ObservedObject var settings: SettingsBox
    @ObservedObject var catalog: MediaCatalog
    private struct OnAir: Equatable { var media: UUID?, input: UUID?, transition: Core.Transition }
    @StateObject private var onAir: Part<OnAir>
    @ObservedObject var model: BinModel
    @State private var naming: Naming?
    @State private var removing: MediaPlaylist?
    @State private var width = 0.0
    /// The whole panel is too narrow for the list of playlists beside the media; the title is their menu then.
    @State private var isNarrow = false
    @Environment(\.accessibilityReduceMotion) private var still
    init(_ e: MediaEngine, _ m: BinModel) { engine = e; store = e.context.workspace.media; settings = e.settings; catalog = e.catalog; model = m; _onAir = StateObject(wrappedValue: Part(e.context.live) { OnAir(media: $0.media?.item.id, input: $0.videoInput, transition: $0.mediaTransition) }) }

    private var lists: [MediaPlaylist] { engine.library.playlists(audio: false) }
    private var folders: [String] { engine.library.folders(audio: false) }
    private var showsInputs: Bool { model.playlist == MediaPlaylist.inputsID }
    private var current: MediaPlaylist? { lists.first { $0.id == model.playlist } }
    private var items: [MediaItem] {
        let all = showsInputs ? engine.library.inputs : current?.items ?? lists.flatMap(\.items), wanted = SearchText(model.search)
        return wanted.isEmpty ? all : all.filter { wanted.matches($0.name) }
    }
    var body: some View {
        let items = items, folded = settings.value.hidesLists || isNarrow
        HStack(spacing: 0) {
            if !folded { HStack(spacing: 0) { column.frame(width: 176); Hairline(vertical: true) }.transition(.move(edge: .leading).combined(with: .opacity)) }
            VStack(spacing: 0) {
                let missing = showsInputs ? 0 : store.items.lazy.filter { !$0.isAudio }.flatMap(\.items).filter(catalog.isMissing).count
                MediaHeader(engine, model, title: showsInputs ? "Video inputs" : current?.name ?? "All media", count: items.count, missing: missing, showsInputs: showsInputs, isFolded: folded, canUnfold: !isNarrow, transition: onAir.value.transition, naming: $naming, create: create, add: pick) {
                    if let i = items.first { model.choose(i.id); model.keys.take() }
                } places: { places }
                content(items)
            }.frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .clipped().animation(still ? nil : DS.Motion.base, value: folded)
        .onGeometryChange(for: Bool.self) { $0.size.width < 400 } action: { isNarrow = $0 }
        .asksToDelete($removing, engine) { if model.playlist == $0 { model.open(nil) } }
        .onAppear { catalog.refresh(store.items.flatMap(\.items)) }
    }

    // MARK: Playlists
    private var column: some View {
        VStack(spacing: 0) {
            PanelHeader("Media") { IconButton("plus", "New playlist") { naming = .new }.namePopover($naming, .new, "New playlist", action: "Create", done: create) }
            ScrollView {
                LazyVStack(spacing: 1) {
                    row(nil, "All media", "square.grid.2x2")
                    row(MediaPlaylist.inputsID, "Video inputs", "video")
                    rows(nil)
                    ForEach(folders, id: \.self) { f in
                        let isOpen = !settings.value.closedFolders.contains(f)
                        FolderRow(name: f, isOpen: isOpen) { withAnimation(still ? nil : DS.Motion.base) { if isOpen { settings.value.closedFolders.insert(f) } else { settings.value.closedFolders.remove(f) } } }
                            .takesDragged("media-playlist") { id in if let id = UUID(uuidString: id) { engine.library.movePlaylist(id, before: nil, folder: f) } }
                            .contextMenu { Button("Rename folder…") { naming = .renamedFolder(f) }; Button("Remove folder") { engine.library.renameFolder(f, to: nil, audio: false) } }
                            .namePopover($naming, .renamedFolder(f), "Folder name", name: f) { n in engine.library.renameFolder(f, to: n, audio: false); if !isOpen { settings.value.closedFolders.remove(f); settings.value.closedFolders.insert(n) } }
                        if isOpen { rows(f) }
                    }
                }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
            }
        }
    }
    private func rows(_ folder: String?) -> some View { let list = lists.filter { $0.folder == folder }, ids = list.map(\.id); return ForEach(list) { playlistRow($0, ids) } }
    private func row(_ id: UUID?, _ title: String, _ symbol: String) -> some View {
        HStack(spacing: DS.Space.m) { Image(systemName: symbol).font(DS.body).frame(width: 18); Text(title).lineLimit(1) }.dsRow(selected: model.playlist == id).onTapGesture { model.open(id) }.accessibilityAddTraits(.isButton)
    }
    private func playlistRow(_ p: MediaPlaylist, _ ids: [UUID]) -> some View {
        HStack { Text(p.name).lineLimit(1); Spacer(minLength: 0); Text("\(p.items.count)").font(DS.caption).foregroundStyle(DS.ink4) }
            .dsRow(selected: model.playlist == p.id).onTapGesture { model.open(p.id) }.accessibilityElement(children: .combine).accessibilityAddTraits(.isButton)
            .namePopover($naming, .playlist(p.id), "Playlist name", name: p.name) { n in engine.library.change(playlist: p.id, "Rename playlist") { $0.name = n } }
            .background { Color.clear.namePopover($naming, .folder(of: p.id), "New folder", action: "Create") { put(p, in: $0) } }
            .contextMenu {
                Button("Rename…") { naming = .playlist(p.id) }
                Menu("Folder") {
                    Tick("None", p.folder == nil) { put(p, in: nil) }
                    ForEach(folders, id: \.self) { f in Tick(f, f == p.folder) { put(p, in: f) } }
                    Divider(); Button("New folder…") { naming = .folder(of: p.id) }
                }
                Toggle("Repeat from the start", isOn: Binding { p.repeats == true } set: { v in engine.library.change(playlist: p.id) { $0.repeats = v ? true : nil } })
                Divider(); Button("Delete…", role: .destructive) { removing = p }
            }
            .movesPlaylist(engine, p, among: ids)
    }
    private func create(_ name: String) { model.open(engine.library.addPlaylist(name, audio: false, folder: current?.folder)) }
    private func put(_ p: MediaPlaylist, in folder: String?) { engine.library.change(playlist: p.id, "Move playlist") { $0.folder = folder } }
    /// The same playlists as a menu, for when their list is folded away.
    @ViewBuilder private var places: some View {
        place(nil, "All media"); place(MediaPlaylist.inputsID, "Video inputs")
        Divider()
        ForEach(lists.filter { $0.folder == nil }) { place($0.id, $0.name) }
        ForEach(folders, id: \.self) { f in Menu(f) { ForEach(lists.filter { $0.folder == f }) { place($0.id, $0.name) } } }
        Divider()
        Button("New playlist…") { naming = .new }
    }
    private func place(_ id: UUID?, _ title: String) -> some View { Tick(title, model.playlist == id) { model.open(id) } }
    private func pick() { engine.add(MediaItem.choose([.image, .video, .audio], many: true, folders: true), to: current?.id) }

    // MARK: Items
    @ViewBuilder private func content(_ list: [MediaItem]) -> some View {
        if list.isEmpty {
            Group {
                if !model.search.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: "No name contains “\(model.search)”.") }
                else if showsInputs { EmptyState("video", "No video inputs", hint: "Add a camera, a capture device or the test pattern.") { InputMenu(engine: engine, devices: engine.devices, wide: true) } }
                else { EmptyState("photo.on.rectangle.angled", "No media yet", hint: "Drop pictures, videos or whole folders here.") { Button("Add files") { pick() }.buttonStyle(.ds(.outline)) } }
            }.contentShape(.rect).takesMedia(engine, current?.id)
        } else {
            let ids = list.map(\.id), asList = settings.value.showsList, small = settings.value.thumbnailWidth, gap = DS.Space.m
            BinList(engine, model, list, playlist: showsInputs ? MediaPlaylist.inputsID : current?.id, columns: asList ? 1 : max(1, Int((width - 2 * DS.Space.l + gap) / (small + gap))), play: engine.play) {
                if asList { LazyVStack(spacing: 1) { ForEach(list) { i in cell(i, list, ids) { MediaRow(item: i, engine: engine, catalog: catalog, live: isLive(i), selected: model.selection.contains(i.id)) } } }.padding(.horizontal, DS.Space.m) }
                else {
                    LazyVGrid(columns: [GridItem(.adaptive(minimum: small, maximum: small * 1.4), spacing: gap)], spacing: gap) {
                        ForEach(list) { i in cell(i, list, ids) { MediaCard(item: i, engine: engine, catalog: catalog, live: isLive(i), selected: model.selection.contains(i.id)) } }
                    }.padding(.horizontal, DS.Space.l).padding(.bottom, DS.Space.l)
                }
            }.onGeometryChange(for: Double.self) { $0.size.width } action: { width = $0 }
        }
    }
    private func isLive(_ i: MediaItem) -> Bool { i.kind == .input ? onAir.value.input == i.id : onAir.value.media == i.id }
    private func cell<V: View>(_ i: MediaItem, _ list: [MediaItem], _ ids: [UUID], @ViewBuilder _ v: () -> V) -> some View {
        v().contentShape(.rect).onTapGesture { if model.click(i, in: list, NSEvent.modifierFlags) { engine.play(i) } }
            .contextMenu { ItemMenu(engine, i, model.targets(i), i.kind == .input ? [] : lists) }
            .onDrag { MediaDrag.provider(i, moving: model.selection, file: catalog.url(i)) }
            .takesMedia(engine, i.kind == .input ? MediaPlaylist.inputsID : engine.library.playlist(of: i.id)?.id, at: i.id, among: ids, sideways: !settings.value.showsList, gap: settings.value.showsList ? 1 : DS.Space.m)
            .accessibilityElement(children: .combine).accessibilityLabel(i.name).accessibilityAddTraits(.isButton).accessibilityAction { engine.play(i) }
            .onAppear { catalog.want(i) }.id(i.id)
    }
}

/// The name of a folder of playlists. A click opens and closes it.
struct FolderRow: View {
    let name: String, isOpen: Bool, toggle: () -> Void
    var body: some View {
        Button(action: toggle) { HStack(spacing: DS.Space.s) { Image(systemName: "chevron.right").font(DS.caption).imageScale(.small).rotationEffect(.degrees(isOpen ? 90 : 0)); Text(name).font(DS.caption).lineLimit(1); Spacer(minLength: 0) }.foregroundStyle(DS.ink3).padding(.horizontal, DS.Space.m).frame(height: 28).contentShape(.rect) }
            .buttonStyle(.plain).accessibilityLabel("Folder \(name)").accessibilityValue(isOpen ? "Open" : "Closed")
    }
}

struct Badge: View {
    let symbol: String, label: String; var color = DS.ink
    var body: some View { Image(systemName: symbol).font(DS.caption).imageScale(.small).foregroundStyle(color).frame(width: 18, height: 18).background(DS.bg.opacity(0.6), in: .circle).help(label).accessibilityLabel(label) }
}
struct MediaCard: View {
    let item: MediaItem; let engine: MediaEngine; @ObservedObject var catalog: MediaCatalog; let live: Bool, selected: Bool
    @State private var hovering = false
    var body: some View {
        let info = catalog.info[item.path]
        VStack(alignment: .leading, spacing: 5) {
            ZStack {
                if item.kind == .input, live, let s = engine.session(item.id) { SurfaceView(feed: s.feed) } else { Thumbnail(item: item, catalog: catalog) }
                VStack {
                    HStack(spacing: 3) {
                        if let p = info?.problem { Badge(symbol: p == .missing ? "questionmark.folder" : "exclamationmark.triangle", label: p.text, color: DS.bad) }
                        if item.isForeground { Badge(symbol: "square.3.layers.3d.top.filled", label: "Shown instead of the words") }
                        Spacer(minLength: 0)
                    }
                    Spacer(minLength: 0)
                    HStack(spacing: 3) {
                        if item.kind == .video || item.playback == .next { Badge(symbol: item.playback.symbol, label: MediaEnd.now(item)) }
                        Spacer(minLength: 0)
                        if let d = info?.duration { Text(clockText(item.playingTime(of: d))).font(DS.caption.monospacedDigit()).padding(.horizontal, 6).frame(height: 18).background(DS.bg.opacity(0.6), in: .capsule) }
                    }
                }.padding(5)
                // Larger than it looks: a click beside the small sign must not put the item on the screen.
                if hovering { Button { engine.inspect(item.id) } label: { Badge(symbol: "slider.horizontal.3", label: "Edit “\(item.name)”").frame(width: 32, height: 30).contentShape(.rect) }.buttonStyle(.plain).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topTrailing) }
            }.aspectRatio(16 / 9, contentMode: .fit).opacity(info?.problem == nil ? 1 : 0.6).dsCard(selected: selected, live: live)
            Text(item.name).font(DS.caption).foregroundStyle(live || selected ? DS.ink : DS.ink3).lineLimit(1).truncationMode(.middle)
        }.help(item.name).onHover { hovering = $0 }
    }
}
struct MediaRow: View {
    let item: MediaItem; let engine: MediaEngine; @ObservedObject var catalog: MediaCatalog; let live: Bool, selected: Bool
    var body: some View {
        let info = catalog.info[item.path]
        HStack(spacing: DS.Space.l) {
            Thumbnail(item: item, catalog: catalog).frame(width: 44, height: 25).clipShape(.rect(cornerRadius: DS.Radius.s / 2))
            Text(item.name).lineLimit(1).truncationMode(.middle)
            if let p = info?.problem { Text(p.short).font(DS.caption).foregroundStyle(DS.bad) }
            Spacer(minLength: 0)
            if live { Chip("On screen", color: DS.live) }
            if item.isForeground { Text("Instead of the words").font(DS.caption).foregroundStyle(DS.ink3) }
            Text(verbatim: info?.size.map { "\(Int($0.width)) × \(Int($0.height))" } ?? "").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink4).frame(width: 84, alignment: .trailing)
            Image(systemName: item.playback.symbol).font(DS.caption).foregroundStyle(DS.ink4).help(MediaEnd.now(item)).opacity(item.kind == .video ? 1 : 0)
            Text(info?.duration.map { clockText(item.playingTime(of: $0)) } ?? "").font(DS.small.monospacedDigit()).foregroundStyle(DS.ink3).frame(width: 52, alignment: .trailing)
        }.dsRow(selected: selected)
    }
}

/// What can be done with items of either bin.
struct ItemMenu: View {
    let engine: MediaEngine, item: MediaItem, ids: Set<UUID>, playlists: [MediaPlaylist]
    /// Tells when there is a track to wait for.
    @ObservedObject private var lane: TransportLane
    init(_ e: MediaEngine, _ item: MediaItem, _ ids: Set<UUID>, _ playlists: [MediaPlaylist]) { engine = e; self.item = item; self.ids = ids; self.playlists = playlists; lane = e.audio }
    var body: some View {
        let lib = engine.library, sound = item.kind == .audio
        Button("Play") { engine.play(item) }
        if sound {
            if engine.upNext.contains(item.id) { Button("Do not play next") { engine.unqueue(ids) } }
            else { Button("Play after this track") { engine.queue(ids) }.disabled(!engine.hasTrack) }
        }
        else if item.kind != .input {
            Button("Play behind the words") { var i = item; i.isForeground = false; engine.play(i) }
            Button("Play instead of the words") { var i = item; i.isForeground = true; engine.play(i) }
        }
        Button("Edit…") { engine.inspect(item.id) }
        Divider()
        MediaChoiceMenu(item) { f in lib.change(ids) { f(&$0) } }
        if item.kind != .input {
            if !sound { Section("Shown") { ForEach(MediaPlace.allCases, id: \.self) { p in Toggle(p.title, isOn: Binding { item.isForeground == p.isForeground } set: { _ in lib.change(ids) { $0.isForeground = p.isForeground } }) } } }
            Divider()
            Button(engine.catalog.isMissing(item) ? "Locate file…" : "Replace file…") { engine.locate(item.id) }
            if let u = engine.catalog.url(item) { Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([u]) } }
            Button("Duplicate") { lib.duplicate(ids) }
            if playlists.count > 1 { Menu("Move to") { ForEach(playlists) { p in Button(p.name) { lib.move(ids, to: p.id) } } } }
        }
        Divider(); Button(item.kind == .audio ? "Remove from playlist" : "Remove from bin", role: .destructive) { engine.remove(ids) }
    }
}
/// Adds a camera or the test pattern. Nothing is switched on by this.
struct InputMenu: View {
    let engine: MediaEngine; @ObservedObject var devices: CaptureDevices; var wide = false
    var body: some View {
        Menu {
            let known = Set(engine.library.inputs.map(\.path))
            ForEach(devices.video.filter { !known.contains($0.id) }) { d in Button(d.name) { engine.library.addInput(d.name, device: d.id) } }
            if devices.video.allSatisfy({ known.contains($0.id) }) { Text(devices.video.isEmpty ? "No cameras found" : "All cameras are in the list") }
            if !known.contains(InputSession.patternID) { Divider(); Button("Test pattern") { engine.library.addInput("Test pattern", device: InputSession.patternID) } }
        } label: {
            if wide { Text("Add input").font(DS.strong).padding(.horizontal, 14).frame(height: DS.Height.control).overlay { Capsule(style: .circular).strokeBorder(DS.line2) }.contentShape(.capsule) }
            else { Image(systemName: "plus").font(DS.body).foregroundStyle(DS.ink2).frame(width: 30, height: 30).contentShape(.circle) }
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("Add input").accessibilityLabel("Add input").onAppear { devices.reload() }
    }
}
