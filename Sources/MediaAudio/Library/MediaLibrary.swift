import Foundation
import UniformTypeIdentifiers
import Core

/// Changes to the media and audio playlists of the workspace. ⌘Z takes back every one of them.
@MainActor final class MediaLibrary {
    let context: AppContext, settings: SettingsBox, catalog: MediaCatalog
    private var bags: [UUID: [UUID]] = [:], played: [UUID: Set<UUID>] = [:]
    init(_ c: AppContext, settings: SettingsBox, catalog: MediaCatalog) { context = c; self.settings = settings; self.catalog = catalog }

    var all: [MediaPlaylist] { context.workspace.media.items }
    /// The only way to change anything. `key`: what is dragged or typed stays one step of undo; see `Store.edit`.
    private func edit(_ name: String, as key: String? = nil, _ f: (inout [MediaPlaylist]) -> Void) {
        let store = context.workspace.media, undo = context.undo
        if let key { store.edit(name, undo, as: "\(name)/\(key)", f) } else { undo.step { store.edit(name, undo.lists, f) } }
    }
    /// Playlists of a bin. Those of the DJ panel are kept apart.
    func playlists(audio: Bool) -> [MediaPlaylist] { all.filter { $0.isAudio == audio && $0.dj == nil && $0.id != MediaPlaylist.inputsID } }
    var djPlaylists: [MediaPlaylist] { all.filter { $0.dj != nil } }
    var inputs: [MediaItem] { all.flatMap(\.items).filter { $0.kind == .input } }
    func item(_ id: UUID?) -> MediaItem? { id.flatMap { id in all.lazy.flatMap(\.items).first { $0.id == id } } }
    func playlist(of id: UUID) -> MediaPlaylist? { all.first { $0.items.contains { $0.id == id } } }

    // MARK: Playlists
    @discardableResult func addPlaylist(_ name: String, audio: Bool, folder: String? = nil) -> UUID { var p = MediaPlaylist(name: name, isAudio: audio); p.folder = folder; return add(p) }
    @discardableResult func addDJ(_ name: String, _ rules: DJRules, shuffles: Bool = true, repeats: Bool = true, items: [MediaItem] = []) -> UUID {
        var p = MediaPlaylist(name: name, isAudio: true); p.dj = rules; p.items = items; p.shuffles = shuffles ? true : nil; p.repeats = repeats ? true : nil
        return add(p)
    }
    private func add(_ new: MediaPlaylist) -> UUID {
        let taken = Set(all.filter { $0.isAudio == new.isAudio }.map(\.name)); var p = new, i = 2
        while taken.contains(p.name) { p.name = "\(new.name) \(i)"; i += 1 }
        edit("New playlist") { $0.append(p) }
        return p.id
    }
    func change(playlist id: UUID, _ name: String = "Change playlist", _ f: (inout MediaPlaylist) -> Void) { edit(name, as: id.uuidString) { l in if let i = l.firstIndex(where: { $0.id == id }) { f(&l[i]) } } }
    func removePlaylist(_ id: UUID) { edit("Delete playlist") { $0.removeAll { $0.id == id } } }
    /// Puts a playlist in front of another, or last, and into the folder of its new neighbours.
    func movePlaylist(_ id: UUID, before other: UUID?, folder: String? = nil) {
        edit("Move playlist") { l in
            guard let i = l.firstIndex(where: { $0.id == id }) else { return }
            l[i].folder = folder
            guard id != other else { return }
            let p = l.remove(at: i); l.insert(p, at: other.flatMap { o in l.firstIndex { $0.id == o } } ?? l.count)
        }
    }
    /// Folders are names that playlists carry. One without a playlist is gone; a new name that exists already joins both.
    func folders(audio: Bool) -> [String] { Array(Set(playlists(audio: audio).compactMap(\.folder))).sorted { $0.localizedStandardCompare($1) == .orderedAscending } }
    func renameFolder(_ old: String, to new: String?, audio: Bool) { edit(new == nil ? "Remove folder" : "Rename folder") { l in for i in l.indices where l[i].folder == old && l[i].isAudio == audio { l[i].folder = new } } }

    // MARK: Items
    func change(_ ids: Set<UUID>, _ name: String = "Change media", _ f: (inout MediaItem) -> Void) {
        edit(name, as: ids.count == 1 ? ids.first!.uuidString : "\(ids.hashValue)") { l in for p in l.indices { for i in l[p].items.indices where ids.contains(l[p].items[i].id) { f(&l[p].items[i]) } } }
    }
    func remove(_ ids: Set<UUID>) { edit("Remove from bin") { l in for p in l.indices { l[p].items.removeAll { ids.contains($0.id) } } } }
    /// Moves items, keeping their order, in front of `other` or to the end of the playlist.
    func move(_ ids: Set<UUID>, to playlist: UUID, before other: UUID? = nil) {
        edit("Move media") { l in
            guard let t = l.firstIndex(where: { $0.id == playlist }) else { return }
            let target = l[t], moved = l.flatMap(\.items).filter { ids.contains($0.id) && ($0.kind == .audio) == target.isAudio }, gone = Set(moved.map(\.id))
            // If the place itself is being moved, use the next item that stays.
            var anchor = other
            if let o = other, gone.contains(o), let i = target.items.firstIndex(where: { $0.id == o }) { anchor = target.items[i...].first { !gone.contains($0.id) }?.id }
            for p in l.indices { l[p].items.removeAll { gone.contains($0.id) } }
            l[t].items.insert(contentsOf: moved, at: anchor.flatMap { a in l[t].items.firstIndex { $0.id == a } } ?? l[t].items.count)
        }
    }
    func duplicate(_ ids: Set<UUID>) {
        edit("Duplicate media") { l in for p in l.indices { l[p].items = l[p].items.flatMap { i -> [MediaItem] in guard ids.contains(i.id) else { return [i] }; var c = i; c.id = UUID(); c.name += " copy"; return [i, c] } } }
    }

    /// The version kept in the bin: same item, otherwise same file. A slide or macro then needs only the path.
    func resolved(_ m: MediaItem) -> MediaItem {
        if var i = item(m.id) { i.isForeground = m.isForeground; return i }
        let path = catalog.url(m)?.standardizedFileURL.path ?? m.path
        if var i = all.lazy.filter({ $0.dj == nil }).flatMap(\.items).first(where: { $0.path == m.path || $0.path == path }), i.kind == m.kind { i.isForeground = m.isForeground; return i }
        var out = m
        // An unknown sound is an effect or a track that belongs to a slide: once is enough.
        if m.kind == .audio, m.playback == .loop, m.options == nil { out.playback = .stop }
        return out
    }

    // MARK: What follows
    /// The next item in the same playlist that can play, honouring shuffle and repeat. Nil at the end.
    func next(after id: UUID, step: Int = 1) -> MediaItem? {
        guard let p = playlist(of: id) else { return nil }
        let usable = p.items.filter { $0.kind != .input && ($0.id == id || !catalog.isMissing($0)) }
        if p.shuffles == true {
            // Every item comes once before any comes again.
            var bag = (bags[p.id] ?? usable.map(\.id).shuffled()).filter { b in b != id && usable.contains { $0.id == b } }
            if bag.isEmpty, p.repeats == true { bag = usable.map(\.id).filter { $0 != id }.shuffled(); if bag.isEmpty { return usable.first } }
            guard let n = bag.first else { bags[p.id] = nil; return nil }
            bags[p.id] = Array(bag.dropFirst())
            return usable.first { $0.id == n }
        }
        guard let i = usable.firstIndex(where: { $0.id == id }) else { return nil }
        let j = i + step
        if usable.indices.contains(j) { return usable[j] }
        return p.repeats == true ? (step > 0 ? usable.first : usable.last) : nil
    }

    /// The track a DJ playlist plays next. At random, every track comes once before any comes again, and none twice in a row. Nil when a round is over and `wraps` is false.
    func pick(from p: MediaPlaylist, after last: UUID?, skipping: Set<UUID> = [], wraps: Bool) -> MediaItem? {
        let usable = p.items.filter { !skipping.contains($0.id) && !catalog.isMissing($0) }
        guard !usable.isEmpty else { return nil }
        if p.shuffles == true {
            var left = usable.filter { played[p.id]?.contains($0.id) != true }
            if left.isEmpty { guard wraps else { return nil }; played[p.id] = []; left = usable }
            if left.count > 1 { left.removeAll { $0.id == last } }
            return left.randomElement()
        }
        guard let last, let i = p.items.firstIndex(where: { $0.id == last }) else { return usable.first }
        let after = p.items[(i + 1)...].first { x in usable.contains { $0.id == x.id } }
        return after ?? (wraps ? usable.first : nil)
    }
    func markPlayed(_ id: UUID, in playlist: UUID) { played[playlist, default: []].insert(id) }

    // MARK: Import
    struct ImportResult: Equatable { var added: [UUID] = []; var skipped: [String] = []; var failed: [String] = []; var elsewhere = 0 }
    /// Folders are opened; files that are not media are listed as skipped.
    nonisolated static func files(_ urls: [URL]) -> [URL] {
        urls.flatMap { u -> [URL] in
            guard (try? u.resourceValues(forKeys: [.isDirectoryKey, .isPackageKey])).map({ $0.isDirectory == true && $0.isPackage != true }) == true else { return [u] }
            let e = FileManager.default.enumerator(at: u, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles, .skipsPackageDescendants])
            return (e?.compactMap { $0 as? URL } ?? []).filter { MediaItem.Kind.of($0) != nil }.sorted { $0.path.localizedStandardCompare($1.path) == .orderedAscending }
        }
    }
    /// Adds files to a playlist. Sound goes to audio playlists and pictures to media playlists, wherever they were dropped.
    @discardableResult func add(_ urls: [URL], to playlist: UUID?, before other: UUID? = nil) async -> ImportResult {
        var r = ImportResult(), pictures: [MediaItem] = [], sounds: [MediaItem] = []
        let s = settings.value, folder = context.workspace.mediaURL, copies = context.workspace.copiesMedia
        for u in Self.files(urls) {
            guard let kind = MediaItem.Kind.of(u) else { r.skipped.append(u.lastPathComponent); continue }
            do {
                let at = copies || Workspace.isPassing(u) ? try await Task.detached(priority: .userInitiated) { try Workspace.copy(u, into: folder) }.value : u
                var i = MediaItem(name: u.deletingPathExtension().lastPathComponent, path: at.path, kind: kind)
                i.scaling = s.importScaling; i.isForeground = kind != .audio && s.importForeground; i.playback = kind == .audio ? s.audioPlayback : s.importPlayback
                if kind == .audio { sounds.append(i) } else { pictures.append(i) }
            } catch { r.failed.append(u.lastPathComponent) }
        }
        for (list, audio) in [(pictures, false), (sounds, true)] where !list.isEmpty {
            let wanted = all.first { $0.id == playlist && $0.isAudio == audio && $0.id != MediaPlaylist.inputsID }?.id
            if wanted == nil, playlist != nil { r.elsewhere += list.count }
            let target = wanted ?? playlists(audio: audio).first?.id ?? addPlaylist(audio ? "Music" : "Backgrounds", audio: audio)
            change(playlist: target, "Add media") { p in p.items.insert(contentsOf: list, at: (wanted == nil ? nil : other).flatMap { o in p.items.firstIndex { $0.id == o } } ?? p.items.count) }
            r.added += list.map(\.id)
        }
        return r
    }

    // MARK: Missing files
    func missing() -> [MediaItem] { all.flatMap(\.items).filter { $0.kind != .input && catalog.url($0) == nil } }
    /// Points an item, and every other one that used the same file, to a new place.
    func relink(_ id: UUID, to u: URL) {
        guard let old = item(id)?.path else { return }
        change(Set(all.flatMap(\.items).filter { $0.path == old }.map(\.id)), "Find file") { $0.path = u.path }
        catalog.refresh(all.flatMap(\.items))
    }
    /// Files in a folder that match missing ones by name. The same kind is required; an exact name wins over a different extension.
    nonisolated static func matches(for items: [MediaItem], in folder: URL) -> [String: URL] {
        var exact: [String: URL] = [:], loose: [String: URL] = [:]
        for u in files([folder]) { exact[u.lastPathComponent.lowercased()] = exact[u.lastPathComponent.lowercased()] ?? u; let b = u.deletingPathExtension().lastPathComponent.lowercased(); loose[b] = loose[b] ?? u }
        var out: [String: URL] = [:]
        for i in items {
            let u = URL(fileURLWithPath: i.path)
            if let hit = exact[u.lastPathComponent.lowercased()] ?? loose[u.deletingPathExtension().lastPathComponent.lowercased()], MediaItem.Kind.of(hit) == i.kind { out[i.path] = hit }
        }
        return out
    }
    @discardableResult func relinkMissing(in folder: URL) async -> Int {
        let lost = missing()
        let found = await Task.detached(priority: .userInitiated) { Self.matches(for: lost, in: folder) }.value
        change(Set(lost.filter { found[$0.path] != nil }.map(\.id)), "Find files") { if let u = found[$0.path] { $0.path = u.path } }
        catalog.refresh(all.flatMap(\.items))
        return lost.filter { found[$0.path] != nil }.count
    }

    // MARK: Inputs
    @discardableResult func addInput(_ name: String, device: String) -> UUID {
        if let i = inputs.first(where: { $0.path == device }) { return i.id }
        var i = MediaItem(name: name, path: device, kind: .input); i.scaling = .fit
        edit("Add input") { l in
            if !l.contains(where: { $0.id == MediaPlaylist.inputsID }) { var p = MediaPlaylist(name: "Video inputs"); p.id = MediaPlaylist.inputsID; l.append(p) }
            if let n = l.firstIndex(where: { $0.id == MediaPlaylist.inputsID }) { l[n].items.append(i) }
        }
        return i.id
    }
}
