import AppKit
import Combine
import Core
import ProFormat
import Render
import SwiftUI

/// Libraries, playlists and search: what the sidebar shows and what can be done with it.
@MainActor final class LibraryModel: ObservableObject {
    enum Source: Hashable, Codable { case library(URL), playlist(UUID) }
    typealias Place = PlaylistRunner.Place

    unowned let show: ShowModel
    var context: AppContext { show.context }
    let files: LibraryFiles
    let index = SearchIndex()
    /// What "go on with the next entry" means.
    private(set) lazy var runner = PlaylistRunner(context) { [weak self] in self?.show.options.continuesPlaylist ?? false } opener: { [weak self] in self?.open($0, at: $1, arrangement: $2) == true ? self?.show.document : nil }
    @Published var source: Source? { didSet { if source != oldValue { rows = RowSelection(); filter = ""; refreshFiles(); show.options.source = source } } }
    @Published private(set) var libraries: [Library] = []
    @Published private(set) var presentations: [URL] = []
    /// Part of a name: narrows the list of the library being looked at. The search on top is another thing, it reads the words of every library.
    @Published var filter = "" { didSet { if filter != oldValue { narrow() } } }
    /// The presentations the filter lets through, in the order of the library.
    @Published private(set) var visible: [URL] = []
    /// Rows selected in the list: file paths in a library, item identifiers in a playlist.
    var picked: Set<String> { get { rows.ids } set { rows.ids = newValue } }
    @Published private var rows = RowSelection()
    @Published var query = "" { didSet { if query != oldValue { runSearch() } } }
    @Published private(set) var hits: [SearchHit] = []
    @Published private(set) var isIndexing = false
    /// Playlist folders that are folded, remembered with the workspace.
    var closedFolders: Set<String> { get { show.options.closedFolders } set { objectWillChange.send(); show.options.closedFolders = newValue } }
    let focusSearch = PassthroughSubject<Void, Never>(), focusFilter = PassthroughSubject<Void, Never>()
    private var watcher: FolderWatcher?
    private var bag: Set<AnyCancellable> = []
    private var indexing: Task<Void, Never>?, searching: Task<Void, Never>?

    init(_ s: ShowModel) {
        show = s; files = LibraryFiles(context: s.context)
        let ws = s.context.workspace
        libraries = ws.libraries
        source = known(s.options.source) ?? libraries.first.map { .library($0.url) }
        ws.$libraries.receive(on: RunLoop.main).sink { [weak self] in self?.take($0) }.store(in: &bag)
        ws.playlists.objectWillChange.receive(on: RunLoop.main).sink { [weak self] _ in self?.playlistsChanged() }.store(in: &bag)
        watcher = FolderWatcher { [weak self] in self?.refresh() }
        watchFolders(); refreshFiles(); reindex(); _ = runner
    }
    /// The same library or playlist as it is now, if it is still there.
    private func known(_ s: Source?) -> Source? {
        switch s {
        case .library(let u)?: libraries.first { $0.url.standardizedFileURL == u.standardizedFileURL }.map { .library($0.url) }
        case .playlist(let id)?: playlist(id) == nil ? nil : s
        case nil: nil
        }
    }
    private func take(_ l: [Library]) {
        if l != libraries { libraries = l }
        if case .library? = source, known(source) == nil { source = l.first.map { .library($0.url) } }
        watchFolders(); refreshFiles(); reindex()
    }
    private func watchFolders() { let ws = context.workspace; watcher?.watch([ws.librariesURL, ws.themesURL] + libraries.filter(\.isExternal).map(\.url)) }
    /// Something changed on disk: lists, open presentations, themes and the index follow.
    func refresh() {
        context.workspace.reloadLibraries()
        refreshFiles(); reindex(); show.refreshTheme()
        for u in Set([show.document?.url, context.live.slide?.document].compactMap { $0 }) {
            guard let d = context.documents.opened(u), FileManager.default.fileExists(atPath: u.path) else { continue }
            do { try d.pickUpOutsideChange() } catch { show.report(error) }
        }
    }
    var library: Library? { if case .library(let u)? = source { libraries.first { $0.url == u } } else { nil } }
    /// Where new presentations go: the open library, or the first of the workspace's own.
    var targetLibrary: Library? { library ?? libraries.first { !$0.isExternal } ?? libraries.first }
    private func refreshFiles() {
        let new = library.map(context.workspace.presentations) ?? []
        if new != presentations { presentations = new; narrow() }
    }
    private var foldedNames: [String: String] = [:]
    private func matches(_ u: URL, _ text: SearchText) -> Bool {
        let name = u.deletingPathExtension().lastPathComponent, folded = foldedNames[name] ?? SearchText.fold(name)
        foldedNames[name] = folded
        return text.matches(folded: folded)
    }
    private func narrow() {
        let text = SearchText(filter), new = text.isEmpty ? presentations : presentations.filter { matches($0, text) }
        if new != visible { visible = new }
        // What is out of sight must not be moved or deleted together with what is seen.
        if library != nil { var r = rows; r.keep(Set(new.map(\.path))); if r != rows { rows = r } }
    }
    /// New files show up even when their names do not fit the filter.
    private func makeRoom(for urls: [URL]) {
        let text = SearchText(filter); if !urls.allSatisfy({ matches($0, text) }) { filter = "" }
    }
    var allPresentations: [URL] { libraries.flatMap(context.workspace.presentations) }

    // MARK: Search
    private func reindex() {
        let urls = allPresentations
        indexing?.cancel(); isIndexing = true
        let planned = context.workspace.playlists.items.flatMap(\.items).compactMap { if case .presentation(let p, _) = $0.content { context.locate(presentation: p) } else { nil } }
        indexing = Task(priority: .utility) { [weak self, index] in
            let announced = await index.announcements(Array(Set(urls + planned)))
            if !Task.isCancelled { self?.take(announcements: announced) }
            await index.update(urls)
            guard !Task.isCancelled else { return }
            self?.isIndexing = false; self?.runSearch()
        }
    }
    private func runSearch() {
        searching?.cancel()
        let q = query
        guard !q.trimmingCharacters(in: .whitespaces).isEmpty else { if !hits.isEmpty { hits = [] }; return }
        searching = Task { [weak self, index] in
            let found = await index.search(q)
            guard !Task.isCancelled, let self, self.query == q else { return }
            // Songs of the library being looked at come first within equal matches.
            let here = Set(self.presentations)
            self.hits = found.enumerated().sorted { a, b in (b.element.score / 100, here.contains(a.element.url) ? 0 : 1, a.offset) < (a.element.score / 100, here.contains(b.element.url) ? 0 : 1, b.offset) }.map(\.element)
        }
    }
    func open(_ h: SearchHit) {
        open(h.url)
        if let c = h.cueID, let e = show.entries.first(where: { $0.cueID.key == c.key }) { show.select(e.id) }
    }

    // MARK: Announcements
    /// Files whose slides go to the announcements layer, by their standardized address.
    @Published private(set) var announcements: Set<URL> = []
    func isAnnouncement(_ u: URL) -> Bool { announcements.contains(u.standardizedFileURL) }
    private func take(announcements new: Set<URL>) {
        var set = new
        // What is open may have changes that are not in the file yet.
        if let d = show.document { if d.content.isAnnouncement { set.insert(d.url) } else { set.remove(d.url) } }
        if set != announcements { announcements = set }
    }
    /// The open presentation was read or changed, also by undo.
    func follow(_ d: PresentationDocument) {
        let on = d.content.isAnnouncement
        if on != announcements.contains(d.url) { if on { announcements.insert(d.url) } else { announcements.remove(d.url) } }
    }
    /// Sends the slides of these presentations to the announcements layer, or back to the main one. What is on air stays where it is until the next slide.
    func setAnnouncement(_ on: Bool, _ urls: [URL]) {
        for u in urls {
            do {
                let d = try context.documents.document(u)
                d.edit(on ? "Turn into announcement" : "Turn into main slides") { $0.isAnnouncement = on }
                follow(d)
                if d !== show.document { d.saveNow(); if let e = d.lastError { throw e } }
            } catch { show.report(error) }
        }
    }

    // MARK: Opening
    @discardableResult func open(_ url: URL, at place: Place? = nil, arrangement: String? = nil) -> Bool {
        do {
            let d = try context.documents.document(url)
            runner.opened(at: place); mark(url, at: place)
            d.arrangement = place == nil ? nil : arrangement
            if context.ui.mode == "browser" { context.ui.mode = "show" } // the slides stand where the page was
            context.documents.current = d; show.takeKeys()
            return true
        } catch { show.report(error); return false }
    }
    /// The row of what is open is the selected one, and no other: the list never points at a song whose slides are not here.
    private func mark(_ url: URL, at place: Place?) {
        switch source {
        case .playlist(let id)?: rows.select(place.flatMap { $0.playlist == id ? $0.item.uuidString : nil })
        default: rows.select(visible.first { $0.standardizedFileURL == url.standardizedFileURL }?.path)
        }
    }
    /// Click on a playlist entry: presentations open, media plays at once.
    func open(_ item: PlaylistItem, in list: UUID) {
        let place = Place(playlist: list, item: item.id)
        switch item.content {
        case .header, .placeholder: return
        case .presentation, .media: guard let url = context.locate(item) else { context.ui.notices.post("“\(item.name)” was not found. Put its file back, or drop it on the playlist again."); return }
            if case .presentation(_, let arrangement) = item.content { open(url, at: place, arrangement: arrangement) } else { runner.play(item, at: place) }
        }
    }

    // MARK: Files
    /// Runs a change of files, says what went wrong and reads the lists again. The files it answers with are seen afterwards, whatever the filter.
    private func attempt(_ f: () throws -> [URL]) {
        do { let new = try f(); if library != nil { let keep = rows; makeRoom(for: new); rows = keep } } catch { show.report(error) }
        refresh()
    }
    func newPresentation() { guard targetLibrary != nil else { return }; show.present(.newPresentation) }
    func create(_ name: String, in l: Library, size: ProSize) {
        attempt { let d = try files.create(name, in: l, size: size); source = .library(l.url); runner.opened(at: nil); context.documents.current = d; rows.select(d.url.path); return [d.url] }
        if let first = show.entries.first { show.select(first.id) }
    }
    func rename(_ url: URL) {
        show.present(.name(NameRequest(title: "Rename presentation", text: url.deletingPathExtension().lastPathComponent, button: "Rename") { [weak self] n in self?.attempt { let to = try self!.files.rename(url, to: n); self!.rows.select(to.path); return [to] } }))
    }
    /// The copies lie right behind their originals, which stay selected and open.
    func duplicate(_ urls: [URL]) { attempt { try urls.map { try files.duplicate($0) } } }
    func move(_ urls: [URL], to l: Library) { attempt { for u in urls { _ = try files.move(u, to: l) }; return [] } }
    /// What a drop brings: dragging one of several selected presentations takes all of them.
    func dropped(_ urls: [URL]) -> [URL] {
        guard library != nil, picked.count > 1, urls.count == 1, let one = presentations.first(where: { $0.standardizedFileURL == urls[0].standardizedFileURL }), picked.contains(one.path) else { return urls }
        return visible.filter { picked.contains($0.path) }
    }
    /// Presentations dropped on a library. Those of another library move; files from elsewhere are copied, so the originals stay where they are.
    func bring(_ urls: [URL], to l: Library) {
        let homes = Set(libraries.map { $0.url.standardizedFileURL.path }), list = urls.filter { $0.pathExtension.lowercased() == "pro" }
        guard !list.isEmpty else { return }
        attempt { for u in list { _ = try homes.contains(u.standardizedFileURL.deletingLastPathComponent().path) ? files.move(u, to: l) : files.duplicate(u, to: l) }; return l == library ? list : [] }
    }
    func trash(_ urls: [URL]) {
        guard let first = urls.first else { return }
        let one = urls.count == 1, onAir = urls.contains { $0.standardizedFileURL == context.live.slide?.document }
        show.present(.confirm(Confirm(title: one ? "Move “\(first.deletingPathExtension().lastPathComponent)” to the Trash?" : "Move \(urls.count) presentations to the Trash?",
                                      text: (onAir ? "It is on air now. " : "") + "You can put \(one ? "it" : "them") back from the Trash in Finder. Playlists that use \(one ? "it" : "them") will show a missing file.", button: "Move to Trash") { [weak self] in
            self?.attempt { try self!.files.trash(urls); return [] }
        }))
    }
    func reveal(_ urls: [URL]) { NSWorkspace.shared.activateFileViewerSelecting(urls) }
    func newLibrary() { show.present(.name(NameRequest(title: "New library", text: "", button: "Create", hint: "A library is a folder of presentations.") { [weak self] n in self?.attempt { let l = try self!.files.createLibrary(n); self!.source = .library(l.url); return [] } })) }
    func addFolder() {
        let p = NSOpenPanel(); p.canChooseDirectories = true; p.canChooseFiles = false; p.prompt = "Add"; p.message = "Choose a folder with .pro presentations. It stays where it is."
        guard p.runModal() == .OK, let u = p.url else { return }
        attempt { files.addExternal(u); source = .library(u); return [] }
    }
    func rename(_ l: Library) { show.present(.name(NameRequest(title: "Rename library", text: l.name, button: "Rename") { [weak self] n in self?.attempt { let new = try self!.files.renameLibrary(l, to: n); self!.source = .library(new.url); return [] } })) }
    func remove(_ l: Library) {
        let n = context.workspace.presentations(in: l).count
        if l.isExternal {
            show.present(.confirm(Confirm(title: "Remove “\(l.name)” from Amvon?", text: "The folder and its files stay on disk.", button: "Remove") { [weak self] in self?.attempt { self!.files.removeExternal(l); return [] } }))
        } else {
            show.present(.confirm(Confirm(title: "Move library “\(l.name)” to the Trash?", text: n == 0 ? "It is empty." : "\(n) presentation\(n == 1 ? "" : "s") will move with it. You can put the folder back from the Trash in Finder.", button: "Move to Trash") { [weak self] in self?.attempt { try self!.files.trashLibrary(l); return [] } }))
        }
    }

    // MARK: Playlists
    var playlists: [Playlist] { context.workspace.playlists.items }
    func playlist(_ id: UUID) -> Playlist? { playlists.first { $0.id == id } }
    var currentPlaylist: Playlist? { if case .playlist(let id)? = source { playlist(id) } else { nil } }
    var folders: [String] { var seen: Set<String> = []; return playlists.compactMap(\.folder).filter { seen.insert($0).inserted } }
    private func playlistsChanged() {
        objectWillChange.send()
        if case .playlist? = source, known(source) == nil { source = libraries.first.map { .library($0.url) } }
        // The arrangement of the open entry may have come back with an undo.
        if let d = show.document, case .presentation(_, let a)? = openEntry(of: d)?.content, d.arrangement != a { d.arrangement = a }
    }
    /// Every change of a playlist goes through here, so ⌘Z takes it back.
    private func change(_ name: String, _ f: (inout [Playlist]) -> Void) { context.workspace.playlists.edit(name, context.undo.lists, f) }
    private func change(_ name: String, _ id: UUID, _ f: (inout Playlist) -> Void) { change(name) { all in if let i = all.firstIndex(where: { $0.id == id }) { f(&all[i]) } } }
    private func change(_ name: String, _ item: UUID, in list: UUID, _ f: (inout PlaylistItem) -> Void) { change(name, list) { p in if let i = p.items.firstIndex(where: { $0.id == item }) { f(&p.items[i]) } } }

    @discardableResult func addPlaylist(_ name: String, folder: String? = nil) -> Playlist { var p = Playlist(name: name); p.folder = folder; change("Add playlist") { $0.append(p) }; source = .playlist(p.id); return p }
    func newPlaylist(in folder: String? = nil) { show.present(.name(NameRequest(title: "New playlist", text: Date().formatted(.dateTime.day().month(.wide).year()), button: "Create") { [weak self] in self?.addPlaylist($0, folder: folder) })) }
    func renamePlaylist(_ p: Playlist) { show.present(.name(NameRequest(title: "Rename playlist", text: p.name, button: "Rename") { [weak self] n in self?.change("Rename playlist", p.id) { $0.name = n } })) }
    func duplicatePlaylist(_ p: Playlist) {
        var c = p; c.id = UUID(); c.name += " copy"; for i in c.items.indices { c.items[i].id = UUID() }
        change("Duplicate playlist") { all in all.insert(c, at: all.firstIndex { $0.id == p.id }.map { $0 + 1 } ?? all.count) }; source = .playlist(c.id)
    }
    func deletePlaylist(_ p: Playlist) {
        show.present(.confirm(Confirm(title: "Delete playlist “\(p.name)”?", text: "Only the plan is deleted. The presentations stay in their libraries.", button: "Delete") { [weak self] in self?.change("Delete playlist") { $0.removeAll { $0.id == p.id } } }))
    }
    /// Nil takes the playlist out of its folder.
    func movePlaylist(_ id: UUID, toFolder f: String?) { change("Move playlist", id) { $0.folder = f } }
    func newFolder(for p: Playlist) { show.present(.name(NameRequest(title: "New playlist folder", text: "", button: "Create", hint: "“\(p.name)” moves into it.") { [weak self] in self?.movePlaylist(p.id, toFolder: $0) })) }
    func renameFolder(_ f: String) { show.present(.name(NameRequest(title: "Rename folder", text: f, button: "Rename") { [weak self] in self?.renameFolder(f, to: $0) })) }
    /// Nil removes the folder and keeps its playlists.
    func renameFolder(_ f: String, to n: String?) {
        change(n == nil ? "Remove folder" : "Rename folder") { all in for i in all.indices where all[i].folder == f { all[i].folder = n } }
        if closedFolders.contains(f) { closedFolders.remove(f); if let n { closedFolders.insert(n) } }
    }
    /// Puts a playlist beside another one, into the same folder, or on a folder: then it is the last one there.
    func movePlaylist(_ id: UUID, to mark: DropMark, folder: String?) {
        let other = UUID(uuidString: mark.row); guard id != other else { return }
        change("Move playlist") { all in
            guard let from = all.firstIndex(where: { $0.id == id }) else { return }
            var p = all.remove(at: from); p.folder = folder
            let at = all.firstIndex { $0.id == other }
            all.insert(p, at: at.map { if case .after = mark { $0 + 1 } else { $0 } } ?? all.count)
        }
    }

    // MARK: Playlist entries
    /// What a file becomes in a playlist.
    func entry(_ url: URL) -> PlaylistItem? {
        let name = url.deletingPathExtension().lastPathComponent
        if url.pathExtension.lowercased() == "pro" { return PlaylistItem(name: name, content: .presentation(path: url.standardizedFileURL.path, arrangement: nil)) }
        return context.mediaItem(adding: url).map { PlaylistItem(name: name, content: .media(path: $0.path)) }
    }
    /// The entry behind the given one; nil for the last.
    func entry(after id: UUID, in list: UUID) -> UUID? { playlist(list).flatMap { p in p.items.firstIndex { $0.id == id }.flatMap { p.items.indices.contains($0 + 1) ? p.items[$0 + 1].id : nil } } }
    /// Adds files before an entry, or at the end. A single file dropped on a placeholder fills it.
    @discardableResult func insert(_ urls: [URL], in list: UUID, before item: UUID? = nil, filling: Bool = false) -> Bool {
        let new = urls.compactMap(entry)
        guard !new.isEmpty else { return false }
        if filling, new.count == 1, let id = item, playlist(list)?.items.first(where: { $0.id == id })?.content == .placeholder { change("Fill placeholder", id, in: list) { $0.content = new[0].content; $0.name = new[0].name } }
        else { insert(new, in: list, before: item) }
        return true
    }
    func insert(_ new: [PlaylistItem], in list: UUID, before item: UUID? = nil) {
        change(new.count == 1 ? "Add entry" : "Add entries", list) { p in p.items.insert(contentsOf: new, at: item.flatMap { id in p.items.firstIndex { $0.id == id } } ?? p.items.count) }
        if source == .playlist(list) { rows.select(Set(new.map(\.id.uuidString)), from: new.last?.id.uuidString) }
    }
    func moveItems(_ ids: Set<UUID>, in list: UUID, before item: UUID?) {
        change(ids.count == 1 ? "Move entry" : "Move entries", list) { p in p.items.move(IndexSet(p.items.indices.filter { ids.contains(p.items[$0].id) }), before: item.flatMap { id in p.items.firstIndex { $0.id == id } } ?? p.items.count) }
    }
    /// To the end of another playlist, or a copy there.
    func moveItems(_ ids: Set<UUID>, from: UUID, to: UUID, copying: Bool) {
        guard from != to || copying, var moved = playlist(from)?.items.filter({ ids.contains($0.id) }), !moved.isEmpty else { return }
        if copying { for i in moved.indices { moved[i].id = UUID() } }
        change((copying ? "Copy " : "Move ") + (moved.count == 1 ? "entry" : "entries")) { all in
            if !copying, let i = all.firstIndex(where: { $0.id == from }) { all[i].items.removeAll { ids.contains($0.id) } }
            if let i = all.firstIndex(where: { $0.id == to }) { all[i].items += moved }
        }
    }
    func removeItems(_ ids: Set<UUID>, in list: UUID) { change(ids.count == 1 ? "Remove entry" : "Remove entries", list) { $0.items.removeAll { ids.contains($0.id) } }; picked.subtract(ids.map(\.uuidString)) }
    func addHeader(to list: UUID, before: UUID? = nil) {
        show.present(.name(NameRequest(title: "New heading", text: "", button: "Add") { [weak self] in self?.insert([PlaylistItem(name: $0, content: .header(ProColor(0.47, 0.36, 0.72)))], in: list, before: before) }))
    }
    func addPlaceholder(to list: UUID, before: UUID? = nil) {
        show.present(.name(NameRequest(title: "New placeholder", text: "", button: "Add", hint: "Holds a place in the plan until you drop a presentation on it.") { [weak self] in self?.insert([PlaylistItem(name: $0, content: .placeholder)], in: list, before: before) }))
    }
    func addMedia(to list: UUID, before: UUID? = nil) { insert(MediaItem.choose([.image, .video, .audio], many: true), in: list, before: before) }
    func renameItem(_ i: PlaylistItem, in list: UUID) {
        show.present(.name(NameRequest(title: "Rename entry", text: i.name, button: "Rename") { [weak self] n in self?.change("Rename entry", i.id, in: list) { $0.name = n } }))
    }
    func setColor(_ c: ProColor, of i: PlaylistItem, in list: UUID) { change("Change colour", i.id, in: list) { $0.content = .header(c) } }
    /// The playlist entry this presentation was opened from. Nil when it was opened by itself.
    private func openEntry(of d: PresentationDocument) -> PlaylistItem? {
        guard let p = runner.open, let i = playlist(p.playlist)?.items.first(where: { $0.id == p.item }), context.locate(i)?.standardizedFileURL == d.url.standardizedFileURL else { return nil }
        return i
    }
    /// Remembers the arrangement for the playlist entry the document was opened from. False when it was opened by itself.
    func setArrangement(_ id: String?, for d: PresentationDocument) -> Bool {
        guard let p = runner.open, let i = openEntry(of: d) else { return false }
        change("Choose arrangement", i.id, in: p.playlist) { $0.content = .presentation(path: d.url.path, arrangement: id ?? "") }
        return true
    }

    // MARK: Selecting and dragging rows
    /// The playlist or the entries on their way inside the sidebar.
    var dragged: DraggedRow?
    /// Plain click selects one row, Command toggles, Shift extends. Returns true for a plain click, which also opens.
    func pick(_ id: String, in order: [String], _ m: NSEvent.ModifierFlags) -> Bool { show.side = .sidebar; return rows.click(id, in: order, m) }
    /// A click on a library or a playlist.
    func choose(_ s: Source) { show.side = .sidebar; source = s }
    /// Delete in the sidebar: entries leave their playlist, presentations go to the Trash once that was confirmed.
    func deletePicked() {
        let ids = Set(currentPlaylist?.items.map(\.id).filter { picked.contains($0.uuidString) } ?? []), files = library == nil ? [] : visible.filter { picked.contains($0.path) }
        if let p = currentPlaylist, !ids.isEmpty { removeItems(ids, in: p.id) } else if !files.isEmpty { trash(files) } else { NSSound.beep() }
    }
}
