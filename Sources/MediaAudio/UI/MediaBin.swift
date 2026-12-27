import SwiftUI
import UniformTypeIdentifiers
import Core
import Render

/// Selection shared by a bin and its keyboard and menu commands.
@MainActor final class BinModel: ObservableObject {
    @Published var playlist: UUID?
    @Published var selection: Set<UUID> = []
    @Published var search = ""
    var anchor: UUID?
    /// ⌘ adds or removes, ⇧ extends. Returns true for a plain click, which plays.
    func click(_ i: MediaItem, in list: [MediaItem], _ keys: NSEvent.ModifierFlags) -> Bool {
        if keys.contains(.command) { if !selection.insert(i.id).inserted { selection.remove(i.id) }; anchor = i.id; return false }
        if keys.contains(.shift), let a = list.firstIndex(where: { $0.id == anchor }), let b = list.firstIndex(where: { $0.id == i.id }) { selection = Set(list[min(a, b)...max(a, b)].map(\.id)); return false }
        selection = [i.id]; anchor = i.id; return true
    }
    func step(_ d: Int, in list: [MediaItem]) {
        guard !list.isEmpty else { return }
        let i = list.firstIndex { $0.id == anchor }.map { min(list.count - 1, max(0, $0 + d)) } ?? 0
        anchor = list[i].id; selection = [list[i].id]
    }
    /// What an action on `i` applies to: the whole selection when `i` is part of it.
    func targets(_ i: MediaItem) -> Set<UUID> { selection.contains(i.id) ? selection : [i.id] }
}

struct MediaBin: View {
    @ObservedObject var engine: MediaEngine
    @ObservedObject var store: Store<MediaPlaylist>
    @ObservedObject var settings: SettingsBox
    @ObservedObject var catalog: MediaCatalog
    private let live: LiveState
    private struct OnAir: Equatable { var media: UUID?, input: UUID?, transition: Core.Transition }
    @StateObject private var onAir: Part<OnAir>
    @ObservedObject var model: BinModel
    @State private var renaming: UUID?
    @State private var removing: MediaPlaylist?
    @State private var target: UUID?
    @FocusState private var focused: Bool
    @Environment(\.accessibilityReduceMotion) private var still
    init(_ e: MediaEngine, _ m: BinModel) { engine = e; store = e.context.workspace.media; settings = e.settings; catalog = e.catalog; live = e.context.live; model = m; _onAir = StateObject(wrappedValue: Part(e.context.live) { OnAir(media: $0.media?.item.id, input: $0.videoInput, transition: $0.mediaTransition) }) }

    private var lists: [MediaPlaylist] { engine.library.playlists(audio: false) }
    private var showsInputs: Bool { model.playlist == MediaPlaylist.inputsID }
    private var current: MediaPlaylist? { lists.first { $0.id == model.playlist } }
    private var items: [MediaItem] {
        let all = showsInputs ? engine.library.inputs : current?.items ?? lists.flatMap(\.items), q = model.search.trimmingCharacters(in: .whitespaces)
        return q.isEmpty ? all : all.filter { $0.name.localizedStandardContains(q) }
    }
    var body: some View {
        HStack(spacing: 0) {
            if !settings.value.hidesLists { HStack(spacing: 0) { column.frame(width: 176); Hairline(vertical: true) }.transition(.move(edge: .leading).combined(with: .opacity)) }
            VStack(spacing: 0) {
                header
                if engine.notice != nil { NoticeBar(engine: engine) }
                content
            }.frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .clipped().animation(still ? nil : DS.Motion.base, value: settings.value.hidesLists)
        .confirmationDialog("Delete the playlist “\(removing?.name ?? "")”?", isPresented: Binding { removing != nil } set: { if !$0 { removing = nil } }, presenting: removing) { p in
            Button("Delete playlist", role: .destructive) { engine.library.removePlaylist(p.id); if model.playlist == p.id { model.playlist = nil } }
        } message: { _ in Text("The files stay on disk.") }
        .onAppear { catalog.refresh(store.items.flatMap(\.items)) }
    }

    // MARK: Playlists
    private var column: some View {
        VStack(spacing: 0) {
            PanelHeader("Media") { IconButton("plus", "New playlist", action: addPlaylist) }
            ScrollView {
                LazyVStack(spacing: 1) {
                    row(nil, "All media", "square.grid.2x2")
                    row(MediaPlaylist.inputsID, "Video inputs", "video")
                    ForEach(lists.filter { $0.folder == nil }) { playlistRow($0) }
                    ForEach(Array(Set(lists.compactMap(\.folder))).sorted { $0.localizedStandardCompare($1) == .orderedAscending }, id: \.self) { f in
                        FolderRows(name: f) { ForEach(lists.filter { $0.folder == f }) { playlistRow($0) } }
                    }
                }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
            }
        }
    }
    private func addPlaylist() { let id = engine.library.addPlaylist("Playlist", audio: false, folder: current?.folder); model.playlist = id; renaming = id }
    private func row(_ id: UUID?, _ title: String, _ symbol: String) -> some View {
        HStack(spacing: DS.Space.m) { Image(systemName: symbol).font(DS.body).frame(width: 18); Text(title).lineLimit(1) }.dsRow(selected: model.playlist == id).onTapGesture { model.playlist = id; model.selection = [] }.accessibilityAddTraits(.isButton)
    }
    private func playlistRow(_ p: MediaPlaylist) -> some View {
        HStack { Text(p.name).lineLimit(1); Spacer(minLength: 0); Text("\(p.items.count)").font(DS.caption).foregroundStyle(DS.ink4) }
            .dsRow(selected: model.playlist == p.id || target == p.id).onTapGesture { model.playlist = p.id; model.selection = [] }.accessibilityElement(children: .combine).accessibilityAddTraits(.isButton)
            .popover(isPresented: Binding { renaming == p.id } set: { if !$0 { renaming = nil } }) { NamePrompt(title: "Playlist name", name: p.name) { n in engine.library.change(playlist: p.id) { $0.name = n } } }
            .contextMenu {
                Button("Rename…") { renaming = p.id }
                Menu("Folder") {
                    Button("None") { engine.library.change(playlist: p.id) { $0.folder = nil } }
                    ForEach(Array(Set(lists.compactMap(\.folder))).sorted(), id: \.self) { f in Button(f) { engine.library.change(playlist: p.id) { $0.folder = f } } }
                    Divider(); Button("New folder") { let used = Set(lists.compactMap(\.folder)); var n = "Folder", i = 2; while used.contains(n) { n = "Folder \(i)"; i += 1 }; engine.library.change(playlist: p.id) { $0.folder = n } }
                }
                Toggle("Repeat from the start", isOn: Binding { p.repeats == true } set: { v in engine.library.change(playlist: p.id) { $0.repeats = v ? true : nil } })
                Divider(); Button("Delete…", role: .destructive) { removing = p }
            }
            .onDrag { NSItemProvider(object: p.id.uuidString as NSString) }
            .onDrop(of: MediaDrag.types + [.plainText], delegate: PlaylistDrop(engine: engine, playlist: p.id, target: $target))
    }

    // MARK: Header
    private var header: some View {
        HStack(spacing: DS.Space.m) {
            let hidden = settings.value.hidesLists, title = showsInputs ? "Video inputs" : current?.name ?? "All media"
            IconButton("sidebar.left", hidden ? "Show the list of playlists" : "Hide the list of playlists", size: 28) { settings.value.hidesLists.toggle() }.padding(.leading, -DS.Space.s)
            if hidden {
                // With the list away, its choices are behind the title.
                Menu { places } label: { HStack(spacing: DS.Space.s) { Text(title).font(DS.strong).lineLimit(1); Image(systemName: "chevron.down").font(DS.text(8, .medium)).foregroundStyle(DS.ink3) }.contentShape(.rect) }
                    .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).layoutPriority(1).help("Choose a playlist")
                    .popover(isPresented: Binding { renaming != nil && settings.value.hidesLists } set: { if !$0 { renaming = nil } }) { if let p = lists.first(where: { $0.id == renaming }) { NamePrompt(title: "Playlist name", name: p.name) { n in engine.library.change(playlist: p.id) { $0.name = n } } } }
            } else { Text(title).font(DS.strong).lineLimit(1).layoutPriority(1) }
            Text("\(items.count)").font(DS.small.monospacedDigit()).foregroundStyle(DS.ink3)
            let lost = store.items.filter { !$0.isAudio }.flatMap(\.items).filter(catalog.isMissing).count
            if lost > 0, !showsInputs { Button { engine.locateAll() } label: { Label("\(lost) missing", systemImage: "questionmark.folder").font(DS.small).foregroundStyle(DS.bad).lineLimit(1).fixedSize() }.buttonStyle(.plain).help("Search a folder for missing files") }
            Spacer(minLength: DS.Space.m)
            HStack(spacing: DS.Space.s) {
                Image(systemName: "magnifyingglass").font(DS.caption).foregroundStyle(DS.ink3)
                TextField("Search", text: $model.search).textFieldStyle(.plain).font(DS.small)
                if !model.search.isEmpty { Button { model.search = "" } label: { Image(systemName: "xmark.circle.fill").foregroundStyle(DS.ink3) }.buttonStyle(.plain).help("Clear search").accessibilityLabel("Clear search") }
            }.padding(.horizontal, 9).frame(minWidth: 70, idealWidth: 150, maxWidth: 170).frame(height: 28).background(DS.well, in: .capsule).overlay { Capsule(style: .circular).strokeBorder(DS.line) }
            Choice("Transition between media", Binding { onAir.value.transition.kind } set: { live.mediaTransition.kind = $0 }, Core.Transition.Kind.allCases.map { ($0, $0.title) })
            if onAir.value.transition.kind != .cut { NumberField("Transition length in seconds", value: Binding { onAir.value.transition.duration } set: { live.mediaTransition.duration = min(30, max(0, $0)) }, digits: 1, suffix: " s", width: 48) }
            if !settings.value.showsList { SlimSlider("Thumbnail size", value: $settings.value.thumbnailWidth, in: 84...260).frame(width: 64).help("Thumbnail size") }
            IconButton(settings.value.showsList ? "square.grid.2x2" : "list.bullet", settings.value.showsList ? "Show as grid" : "Show as list") { settings.value.showsList.toggle() }
            if showsInputs { InputMenu(engine: engine, devices: engine.devices) } else { IconButton("plus", "Add files") { pick() } }
        }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.m).frame(height: 44)
    }
    @ViewBuilder private var places: some View {
        place(nil, "All media"); place(MediaPlaylist.inputsID, "Video inputs")
        Divider()
        ForEach(lists.filter { $0.folder == nil }) { place($0.id, $0.name) }
        ForEach(Array(Set(lists.compactMap(\.folder))).sorted { $0.localizedStandardCompare($1) == .orderedAscending }, id: \.self) { f in Menu(f) { ForEach(lists.filter { $0.folder == f }) { place($0.id, $0.name) } } }
        Divider()
        Button("New playlist", action: addPlaylist)
    }
    private func place(_ id: UUID?, _ title: String) -> some View { Toggle(title, isOn: Binding { model.playlist == id } set: { _ in model.playlist = id; model.selection = [] }) }
    private func pick() {
        let p = NSOpenPanel(); p.allowsMultipleSelection = true; p.canChooseDirectories = true; p.allowedContentTypes = [.image, .movie, .video, .audio]; p.prompt = "Add"
        if p.runModal() == .OK { engine.add(p.urls, to: current?.id) }
    }

    // MARK: Items
    @ViewBuilder private var content: some View {
        let list = items
        if list.isEmpty {
            Group {
                if !model.search.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: "No name contains “\(model.search)”.") }
                else if showsInputs { EmptyState("video", "No video inputs", hint: "Add a camera, a capture device or the test pattern.") { InputMenu(engine: engine, devices: engine.devices, wide: true) } }
                else { EmptyState("photo.on.rectangle.angled", "No media yet", hint: "Drop pictures, videos or whole folders here.") { Button("Add files") { pick() }.buttonStyle(.ds(.outline)) } }
            }.contentShape(.rect).onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: current?.id, before: nil, target: $target))
        } else {
            ScrollView {
                if settings.value.showsList { LazyVStack(spacing: 1) { ForEach(list) { i in cell(i, list) { MediaRow(item: i, engine: engine, catalog: catalog, live: isLive(i), selected: model.selection.contains(i.id)) } } }.padding(.horizontal, DS.Space.m) }
                else {
                    LazyVGrid(columns: [GridItem(.adaptive(minimum: settings.value.thumbnailWidth, maximum: settings.value.thumbnailWidth * 1.4), spacing: DS.Space.m)], spacing: DS.Space.m) {
                        ForEach(list) { i in cell(i, list) { MediaCard(item: i, engine: engine, catalog: catalog, live: isLive(i), selected: model.selection.contains(i.id)) } }
                    }.padding(.horizontal, DS.Space.l).padding(.bottom, DS.Space.l)
                }
            }
            .contentShape(.rect).onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: current?.id, before: nil, target: $target))
            .focusable().focusEffectDisabled().focused($focused)
            .onKeyPress(keys: [.leftArrow, .upArrow]) { _ in model.step(-1, in: list); return .handled }.onKeyPress(keys: [.rightArrow, .downArrow]) { _ in model.step(1, in: list); return .handled }
            .onKeyPress(.return) { if let i = list.first(where: { $0.id == model.anchor }) { engine.play(i); return .handled }; return .ignored }
            .onDeleteCommand { remove(model.selection) }
        }
    }
    private func isLive(_ i: MediaItem) -> Bool { i.kind == .input ? onAir.value.input == i.id : onAir.value.media == i.id }
    private func remove(_ ids: Set<UUID>) {
        guard !ids.isEmpty else { return }
        let before = store.items
        engine.library.remove(ids); model.selection = []
        engine.post("Removed \(ids.count) \(ids.count == 1 ? "item" : "items") from the bin. The files stay on disk.", error: false, button: "Undo") { [store] in store.items = before }
    }
    private func cell<V: View>(_ i: MediaItem, _ list: [MediaItem], @ViewBuilder _ v: () -> V) -> some View {
        v().overlay(alignment: .leading) { if target == i.id { Capsule().fill(DS.ink).frame(width: 2).offset(x: -5) } }
            .contentShape(.rect).onTapGesture { focused = true; if model.click(i, in: list, NSEvent.modifierFlags) { engine.play(i) } }
            .contextMenu { ItemMenu(engine: engine, item: i, ids: model.targets(i), playlists: i.kind == .input ? [] : lists) { remove(model.targets(i)) } }
            .onDrag { MediaDrag.provider(i, moving: model.selection, file: catalog.url(i)) }
            .onDrop(of: MediaDrag.types, delegate: ItemDrop(engine: engine, playlist: i.kind == .input ? MediaPlaylist.inputsID : engine.library.playlist(of: i.id)?.id, before: i.id, target: $target))
            .accessibilityElement(children: .combine).accessibilityLabel(i.name).accessibilityAddTraits(.isButton).accessibilityAction { engine.play(i) }
            .onAppear { catalog.want(i) }.id(i.id)
    }
}

/// A folder of playlists that opens and closes.
struct FolderRows<Content: View>: View {
    let name: String; @ViewBuilder let content: () -> Content
    @State private var open = true
    var body: some View {
        Button { withAnimation(DS.Motion.base) { open.toggle() } } label: { HStack(spacing: DS.Space.s) { Image(systemName: "chevron.right").font(DS.caption).imageScale(.small).rotationEffect(.degrees(open ? 90 : 0)); Text(name).font(DS.caption).lineLimit(1); Spacer(minLength: 0) }.foregroundStyle(DS.ink3).padding(.horizontal, DS.Space.m).frame(height: 28).contentShape(.rect) }
            .buttonStyle(.plain).accessibilityLabel("Folder \(name)").accessibilityValue(open ? "Open" : "Closed")
        if open { content() }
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
                        if item.isForeground { Badge(symbol: "square.3.layers.3d.top.filled", label: "Foreground: takes the words off screen") }
                        Spacer(minLength: 0)
                        if hovering { Button { engine.inspect(item.id) } label: { Badge(symbol: "slider.horizontal.3", label: "Edit “\(item.name)”") }.buttonStyle(.plain) }
                    }
                    Spacer(minLength: 0)
                    HStack(spacing: 3) {
                        if item.kind == .video || item.playback == .next { Badge(symbol: item.playback.symbol, label: item.playback.title) }
                        Spacer(minLength: 0)
                        if let d = info?.duration { Text(clockText(item.playingTime(of: d))).font(DS.caption.monospacedDigit()).padding(.horizontal, 6).frame(height: 18).background(DS.bg.opacity(0.6), in: .capsule) }
                    }
                }.padding(5)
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
            if item.isForeground { Text("Foreground").font(DS.caption).foregroundStyle(DS.ink3) }
            Text(verbatim: info?.size.map { "\(Int($0.width)) × \(Int($0.height))" } ?? "").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink4).frame(width: 84, alignment: .trailing)
            Image(systemName: item.playback.symbol).font(DS.caption).foregroundStyle(DS.ink4).help(item.playback.title).opacity(item.kind == .video ? 1 : 0)
            Text(info?.duration.map { clockText(item.playingTime(of: $0)) } ?? "").font(DS.small.monospacedDigit()).foregroundStyle(DS.ink3).frame(width: 52, alignment: .trailing)
        }.dsRow(selected: selected)
    }
}

/// What can be done with items of either bin.
struct ItemMenu: View {
    let engine: MediaEngine, item: MediaItem, ids: Set<UUID>, playlists: [MediaPlaylist], remove: () -> Void
    var body: some View {
        let lib = engine.library, sound = item.kind == .audio
        Button("Play") { engine.play(item) }
        if sound { Button("Play after this track") { engine.upNext.append(item.id) } }
        else if item.kind != .input {
            Button("Play behind the words") { var i = item; i.isForeground = false; engine.play(i) }
            Button("Play instead of the words") { var i = item; i.isForeground = true; engine.play(i) }
        }
        Button("Edit…") { engine.inspect(item.id) }
        Divider()
        MediaChoiceMenu(item) { f in lib.change(ids, f) }
        if item.kind != .input {
            Divider()
            if !sound { Toggle("Foreground", isOn: Binding { item.isForeground } set: { v in lib.change(ids) { $0.isForeground = v } }) }
            Divider()
            Button(engine.catalog.isMissing(item) ? "Locate file…" : "Replace file…") { engine.locate(item.id) }
            if let u = engine.catalog.url(item) { Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([u]) } }
            Button("Duplicate") { lib.duplicate(ids) }
            if playlists.count > 1 { Menu("Move to") { ForEach(playlists) { p in Button(p.name) { lib.move(ids, to: p.id) } } } }
        }
        Divider(); Button("Remove from bin", role: .destructive, action: remove)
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

// MARK: Drops
struct ItemDrop: DropDelegate {
    let engine: MediaEngine, playlist: UUID?, before: UUID?; @Binding var target: UUID?
    private var moves: Bool { !MediaDrag.dragged.isEmpty }
    func validateDrop(info: DropInfo) -> Bool { info.hasItemsConforming(to: MediaDrag.types) }
    func dropEntered(info: DropInfo) { if let before { target = before } }
    func dropExited(info: DropInfo) { if target == before { target = nil } }
    func dropUpdated(info: DropInfo) -> DropProposal? { DropProposal(operation: info.hasItemsConforming(to: [MediaDrag.types[0]]) ? .move : .copy) }
    func performDrop(info: DropInfo) -> Bool {
        target = nil
        if info.hasItemsConforming(to: [MediaDrag.types[0]]) {
            let ids = MediaDrag.dragged; MediaDrag.dragged = []
            guard let playlist else { return false }
            engine.library.move(ids, to: playlist, before: before); return true
        }
        MediaDrag.urls(info.itemProviders(for: [.fileURL])) { engine.add($0, to: playlist, before: before) }
        return true
    }
}
struct PlaylistDrop: DropDelegate {
    let engine: MediaEngine, playlist: UUID; @Binding var target: UUID?
    func dropEntered(info: DropInfo) { target = playlist }
    func dropExited(info: DropInfo) { if target == playlist { target = nil } }
    func performDrop(info: DropInfo) -> Bool {
        target = nil
        if info.hasItemsConforming(to: [MediaDrag.types[0]]) { engine.library.move(MediaDrag.dragged, to: playlist); MediaDrag.dragged = []; return true }
        let files = info.itemProviders(for: [.fileURL])
        if !files.isEmpty { MediaDrag.urls(files) { engine.add($0, to: playlist) }; return true }
        guard let p = info.itemProviders(for: [.plainText]).first else { return false }
        _ = p.loadObject(ofClass: NSString.self) { s, _ in let id = (s as? String).flatMap(UUID.init(uuidString:)); DispatchQueue.main.async { if let id { engine.library.movePlaylist(id, before: playlist) } } }
        return true
    }
}
extension MediaEngine {
    func inspect(_ id: UUID) { inspected = id; context.ui.openWindow("media-inspector") }
}
