import AppKit
import Core
import Render
import SwiftUI

/// What is open, chosen and looked for in a list of media or tracks, shared by its view, its keys and the menus.
@MainActor final class BinModel: ObservableObject {
    @Published private(set) var playlist: UUID?
    @Published var selection: Set<UUID> = []
    @Published var search = ""
    /// The item the arrow keys went to last; the list brings it into view.
    @Published private(set) var reached: UUID?
    /// Where a choice began and where it ends now.
    private(set) var anchor: UUID?, head: UUID?
    /// When something was chosen here last, so that menus know which of the lists is meant.
    private(set) var usedAt = 0.0
    let keys = ListKeys()
    private let keep: (UUID?) -> Void
    /// `keep` remembers the open playlist for the next start.
    init(_ playlist: UUID? = nil, keep: @escaping (UUID?) -> Void = { _ in }) { self.playlist = playlist; self.keep = keep }

    /// Another playlist starts with nothing chosen and nothing looked for.
    func open(_ id: UUID?) { if playlist != id { playlist = id; keep(id) }; search = ""; clear() }
    func clear() { selection = []; anchor = nil; head = nil }
    func choose(_ id: UUID) { selection = [id]; anchor = id; head = id; usedAt = ProcessInfo.processInfo.systemUptime }

    /// ⌘ adds or removes, ⇧ extends. Returns true for a plain click, which plays.
    func click(_ i: MediaItem, in list: [MediaItem], _ held: NSEvent.ModifierFlags) -> Bool {
        keys.take(); usedAt = ProcessInfo.processInfo.systemUptime
        if held.contains(.command) { if !selection.insert(i.id).inserted { selection.remove(i.id) }; anchor = i.id; head = i.id; return false }
        if held.contains(.shift) { if !extend(to: i.id, in: list) { choose(i.id) }; return false }
        choose(i.id); return true
    }
    private func extend(to id: UUID, in list: [MediaItem]) -> Bool {
        guard let a = list.firstIndex(where: { $0.id == anchor }), let b = list.firstIndex(where: { $0.id == id }) else { return false }
        selection = Set(list[min(a, b)...max(a, b)].map(\.id)); head = id; return true
    }
    /// The keys of the list. `columns`: how many items stand side by side, so that ↑ and ↓ go by rows.
    func press(_ k: ListKeys.Key, extends: Bool = false, in list: [MediaItem], columns: Int = 1, play: (MediaItem) -> Void, remove: (Set<UUID>) -> Void) {
        switch k {
        case .open: if let i = list.first(where: { $0.id == head }) { play(i) }
        case .delete:
            let gone = selection.intersection(list.map(\.id)); guard !gone.isEmpty else { return }
            // What stood behind it is chosen next, so the keys can go on from there.
            let last = list.lastIndex { gone.contains($0.id) }!, next = list[last...].first { !gone.contains($0.id) } ?? list[..<last].last { !gone.contains($0.id) }
            clear(); remove(gone); if let next { choose(next.id) }
        case .all: selection = Set(list.map(\.id)); anchor = list.first?.id; head = list.last?.id; usedAt = ProcessInfo.processInfo.systemUptime
        case .leave: clear()
        case .up: step(-columns, extends, list)
        case .down: step(columns, extends, list)
        case .left: step(-1, extends, list)
        case .right: step(1, extends, list)
        }
    }
    private func step(_ d: Int, _ extends: Bool, _ list: [MediaItem]) {
        guard !list.isEmpty else { return }
        var to = 0
        if let i = list.firstIndex(where: { $0.id == head }) {
            to = i + d
            // From the row before the last one the way down leads to the last item, even if nothing stands right below.
            if to >= list.count { to = i / d < (list.count - 1) / d ? list.count - 1 : i } else if to < 0 { to = i }
        }
        if !extends || !extend(to: list[to].id, in: list) { choose(list[to].id) }
        reached = list[to].id
    }
    /// What an action on `i` applies to: the whole choice when `i` is part of it.
    func targets(_ i: MediaItem) -> Set<UUID> { selection.contains(i.id) ? selection : [i.id] }
}

/// The scrolling part of a bin: its keys, a click beside the items, and what is dropped behind the last one.
struct BinList<Content: View>: View {
    let engine: MediaEngine, items: [MediaItem], playlist: UUID?, columns: Int, play: (MediaItem) -> Void, content: Content
    @ObservedObject var model: BinModel
    init(_ e: MediaEngine, _ m: BinModel, _ items: [MediaItem], playlist: UUID?, columns: Int = 1, play: @escaping (MediaItem) -> Void, @ViewBuilder content: () -> Content) { engine = e; model = m; self.items = items; self.playlist = playlist; self.columns = columns; self.play = play; self.content = content() }
    var body: some View {
        ScrollViewReader { place in
            ScrollView { content }.contentShape(.rect).onTapGesture { model.clear(); model.keys.take() }
                .onChange(of: model.reached) { if let id = model.reached { place.scrollTo(id) } }
        }.takesMedia(engine, playlist)
            .listKeys(model.keys) { k, extends in model.press(k, extends: extends, in: items, columns: columns, play: play, remove: engine.remove) }
    }
}

// MARK: Dragging
extension View {
    /// Takes items of the bins and files from the Finder. With `item` the place beside it counts, otherwise they go to the end of `playlist`.
    func takesMedia(_ e: MediaEngine, _ playlist: UUID?, at item: UUID? = nil, among ids: [UUID] = [], sideways: Bool = false, gap: Double = 0) -> some View {
        dropPlace(MediaDrag.types, sideways: sideways, gap: gap, copies: { !MediaDrag.isOurs($0) }) { info, at in e.canTake(info, playlist) ? item == nil ? .inside : at : nil } drop: { info, at in
            e.take(info, playlist, before: item.flatMap { at.follower(of: $0, in: ids) })
        }
    }
    /// A playlist that can be moved among `ids`, and that takes media into itself.
    func movesPlaylist(_ e: MediaEngine, _ p: MediaPlaylist, among ids: [UUID], gap: Double = 1) -> some View {
        let kind = p.dj == nil ? "media-playlist" : "dj-playlist"
        return onDrag { MediaDrag.dragged = []; return Reorder.provider(kind, p.id.uuidString) }
            .dropPlace(MediaDrag.types, gap: gap, copies: { !MediaDrag.isOurs($0) && Reorder.id($0, kind) == nil }) { info, at in Reorder.id(info, kind) != nil ? at : e.canTake(info, p.id) ? .inside : nil } drop: { info, at in
                guard let id = Reorder.id(info, kind).flatMap(UUID.init) else { return e.take(info, p.id, before: nil) }
                e.library.movePlaylist(id, before: at.follower(of: p.id, in: ids), folder: p.folder); return true
            }
    }
}
extension MediaEngine {
    /// Sound stays among sound and pictures among pictures. Files find their place by themselves.
    fileprivate func canTake(_ info: DropInfo, _ playlist: UUID?) -> Bool {
        guard MediaDrag.isOurs(info) else { return info.hasItemsConforming(to: [.fileURL]) }
        guard let p = library.all.first(where: { $0.id == playlist }) else { return false }
        return MediaDrag.dragged.contains { library.item($0).map { ($0.kind == .audio) == p.isAudio && ($0.kind == .input) == (p.id == MediaPlaylist.inputsID) } == true }
    }
    fileprivate func take(_ info: DropInfo, _ playlist: UUID?, before: UUID?) -> Bool {
        if MediaDrag.isOurs(info) { let ids = MediaDrag.dragged; MediaDrag.dragged = []; if let playlist { library.move(ids, to: playlist, before: before) }; return playlist != nil }
        MediaDrag.urls(info.itemProviders(for: [.fileURL])) { self.add($0, to: playlist, before: before) }
        return true
    }
}

/// Asks before a playlist goes, the same in every panel.
struct PlaylistQuestion: ViewModifier {
    let engine: MediaEngine; @Binding var playlist: MediaPlaylist?; let then: (UUID) -> Void
    func body(content: Content) -> some View {
        content.confirmationDialog("Delete the playlist “\(playlist?.name ?? "")”?", isPresented: Binding { playlist != nil } set: { if !$0 { playlist = nil } }, presenting: playlist) { p in
            Button("Delete playlist", role: .destructive) { then(p.id); engine.remove(playlist: p) }
        } message: { _ in Text("The files stay on disk.") }
    }
}
extension View { func asksToDelete(_ p: Binding<MediaPlaylist?>, _ e: MediaEngine, then: @escaping (UUID) -> Void = { _ in }) -> some View { modifier(PlaylistQuestion(engine: e, playlist: p, then: then)) } }
