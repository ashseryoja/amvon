import AppKit
import Combine
import Core
import ProFormat
import Render
import SwiftUI

/// Libraries, playlists and search: what the sidebar shows and what "go on with the next entry" means.
@MainActor final class LibraryModel: ObservableObject {
    enum Source: Hashable { case library(URL), playlist(UUID) }
    struct Place: Equatable { var playlist: UUID, item: UUID }

    unowned let show: ShowModel
    var context: AppContext { show.context }
    let files: LibraryFiles
    let index = SearchIndex()
    @Published var source: Source? { didSet { if source != oldValue { picked = []; filter = ""; refreshFiles() } } }
    @Published private(set) var libraries: [Library] = []
    @Published private(set) var presentations: [URL] = []
    /// Part of a name: narrows the list of the library being looked at. The search on top is another thing, it reads the words of every library.
    @Published var filter = "" { didSet { if filter != oldValue { narrow() } } }
    /// The presentations the filter lets through, in the order of the library.
    @Published private(set) var visible: [URL] = []
    /// Rows selected in the list: file paths in a library, item identifiers in a playlist.
    @Published var picked: Set<String> = []
    @Published var query = "" { didSet { if query != oldValue { runSearch() } } }
    @Published private(set) var hits: [SearchHit] = []
    @Published private(set) var isIndexing = false
    @Published var closedFolders: Set<String> = []
    /// The playlist entry the open presentation came from.
    @Published private(set) var openPlace: Place?
    /// The playlist entry that was shown last; the playlist goes on from here.
    @Published private(set) var shownPlace: Place?
    /// The same for the announcements, which run beside the main slides.
    @Published private(set) var announcedPlace: Place?
    @Published private(set) var isBetweenPresentations = false
    let focusSearch = PassthroughSubject<Void, Never>(), focusFilter = PassthroughSubject<Void, Never>()
    private var watcher: FolderWatcher?
    private var bag: Set<AnyCancellable> = []
    private var indexing: Task<Void, Never>?, searching: Task<Void, Never>?
    private var anchor: String?

    init(_ s: ShowModel) {
        show = s; files = LibraryFiles(context: s.context)
        let ws = s.context.workspace
        libraries = ws.libraries
        source = libraries.first.map { .library($0.url) }
        ws.$libraries.receive(on: RunLoop.main).sink { [weak self] in self?.take($0) }.store(in: &bag)
        ws.playlists.objectWillChange.receive(on: RunLoop.main).sink { [weak self] _ in self?.playlistsChanged() }.store(in: &bag)
        s.context.reachedEnd.sink { [weak self] d in self?.reachedEnd(d) }.store(in: &bag)
        s.context.commands.register { [weak self] c in
            guard let self else { return false }
            let d: Int; switch c { case .nextSlide: d = 1; case .previousSlide: d = -1; default: return false }
            if let a = self.detoured { return self.step(announcement: a, d) }
            return self.isBetweenPresentations && self.goOn(d, from: self.shownPlace)
        }
        watcher = FolderWatcher { [weak self] in self?.refresh() }
        watchFolders(); refreshFiles(); reindex()
    }
    private func take(_ l: [Library]) {
        if l != libraries { libraries = l }
        if case .library(let u)? = source, !l.contains(where: { $0.url.standardizedFileURL == u.standardizedFileURL }) { source = l.first.map { .library($0.url) } }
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
    private func matches(_ u: URL, _ words: [Substring]) -> Bool {
        let name = u.deletingPathExtension().lastPathComponent, folded = foldedNames[name] ?? SearchIndex.fold(name)
        foldedNames[name] = folded
        return words.allSatisfy { folded.contains($0) }
    }
    private func narrow() {
        let words = SearchIndex.fold(filter).split(separator: " "), new = words.isEmpty ? presentations : presentations.filter { matches($0, words) }
        if new != visible { visible = new }
        // What is out of sight must not be moved or deleted together with what is seen.
        if library != nil, !picked.isEmpty { let left = picked.intersection(new.map(\.path)); if left != picked { picked = left } }
    }
    /// New files show up even when their names do not fit the filter.
    private func makeRoom(for urls: [URL]) {
        let words = SearchIndex.fold(filter).split(separator: " ")
        if !words.isEmpty, !urls.allSatisfy({ matches($0, words) }) { filter = "" }
    }
    var allPresentations: [URL] { libraries.flatMap(context.workspace.presentations) }

    // MARK: Search
    private func reindex() {
        let urls = allPresentations
        indexing?.cancel(); isIndexing = true
        let planned = context.workspace.playlists.items.flatMap(\.items).compactMap { if case .presentation(let p, _) = $0.content { URL(fileURLWithPath: p) } else { nil } }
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
            isBetweenPresentations = false; openPlace = place
            d.arrangement = place == nil ? nil : arrangement
            if context.ui.mode == "browser" { context.ui.mode = "show" } // the slides stand where the page was
            context.documents.current = d; show.takeKeys()
            return true
        } catch { show.report(error); return false }
    }
    /// A slide of the open presentation was shown, on the main layer or among the announcements.
    func noteShown(announced: Bool) { if announced { announcedPlace = openPlace } else { isBetweenPresentations = false; shownPlace = openPlace; detour = nil } }
    /// Click on a playlist entry: presentations open, media plays at once.
    func open(_ item: PlaylistItem, in list: UUID) {
        let place = Place(playlist: list, item: item.id)
        switch item.content {
        case .presentation(let path, let arr):
            guard FileManager.default.fileExists(atPath: path) else { return }
            open(URL(fileURLWithPath: path), at: place, arrangement: arr)
        case .media: play(item, at: place)
        case .header, .placeholder: break
        }
    }
    private func play(_ item: PlaylistItem, at place: Place) {
        guard case .media(let path) = item.content, let url = context.resolve(URL(fileURLWithPath: path)), var m = MediaFiles.item(url) else { NSSound.beep(); return }
        shownPlace = place; isBetweenPresentations = true; detour = nil
        if m.kind == .audio { context.commands.run(.audio(m)); return }
        // A clip from the plan is meant to be seen, so the words leave the screen; and it plays once.
        m.isForeground = true; m.playback = .stop
        context.commands.run(.clear(.slide)); context.commands.run(.media(m))
    }

    // MARK: Going through a playlist
    private func reachedEnd(_ d: Int) { if show.options.continuesPlaylist { goOn(d, from: shownPlace) } }
    /// Set while the playlist has gone on from the main slides into an announcement. “Next” then goes through that first, although the main slides are still there below it.
    private var detour: (announcement: URL, over: UUID?)?
    private var detoured: PresentationDocument? {
        guard let t = detour, let a = context.live.announcement?.document, a == t.announcement, context.live.slide?.stamp == t.over else { return nil }
        return context.documents.opened(a)
    }
    /// One slide on or back within an announcement. After its last one the playlist goes on, and the announcement makes room for what follows.
    @discardableResult func step(announcement doc: PresentationDocument, _ d: Int) -> Bool {
        if d > 0, Builds.advanceAnnouncement(context.live) { return true }
        if context.commands.step(d, in: doc, asAnnouncement: true) { return true }
        let last = context.live.announcement?.stamp
        guard show.options.continuesPlaylist, goOn(d, from: announcedPlace) else { return false }
        if context.live.announcement?.stamp == last { context.commands.run(.clear(.announcements)) }
        return true
    }
    /// Shows the next (or previous) entry that has something to show.
    @discardableResult private func goOn(_ d: Int, from place: Place?) -> Bool {
        guard let p = place, let list = playlist(p.playlist), var i = list.items.firstIndex(where: { $0.id == p.item }) else { return false }
        i += d
        while list.items.indices.contains(i) {
            let item = list.items[i], place = Place(playlist: list.id, item: item.id)
            switch item.content {
            case .presentation(let path, let arr) where FileManager.default.fileExists(atPath: path):
                guard open(URL(fileURLWithPath: path), at: place, arrangement: arr), let doc = show.document else { break }
                let seq = doc.sequence()
                if let at = d > 0 ? seq.firstIndex(where: \.cue.isEnabled) : seq.lastIndex(where: \.cue.isEnabled) {
                    let announces = doc.content.isAnnouncement
                    noteShown(announced: announces)
                    guard context.commands.show(cue: seq[at].cue.id, in: doc, position: at) else { return false }
                    detour = announces ? (doc.url, context.live.slide?.stamp) : nil
                    return true
                }
            case .media(let path) where context.resolve(URL(fileURLWithPath: path)) != nil: play(item, at: place); return true
            default: break
            }
            i += d
        }
        return false
    }

    // MARK: Files
    private func attempt(_ f: () throws -> Void) { do { try f() } catch { show.report(error) }; if library != nil { let new = picked; makeRoom(for: new.map { URL(fileURLWithPath: $0) }); picked = new }; refresh() }
    func newPresentation() { guard targetLibrary != nil else { return }; show.present(.newPresentation) }
    func create(_ name: String, in l: Library, size: ProSize) {
        attempt { let d = try files.create(name, in: l, size: size); source = .library(l.url); openPlace = nil; context.documents.current = d; picked = [d.url.path] }
        if let first = show.entries.first { show.select(first.id) }
    }
    func rename(_ url: URL) {
        show.present(.name(NameRequest(title: "Rename presentation", text: url.deletingPathExtension().lastPathComponent, button: "Rename") { [weak self] n in self?.attempt { let to = try self!.files.rename(url, to: n); self!.picked = [to.path] } }))
    }
    func duplicate(_ urls: [URL]) { attempt { let made = try urls.map { try files.duplicate($0) }; picked = Set(made.map(\.path)) } }
    func move(_ urls: [URL], to l: Library) { attempt { for u in urls { _ = try files.move(u, to: l) } } }
    /// What a drop brings: dragging one of several selected presentations takes all of them.
    func dropped(_ urls: [URL]) -> [URL] {
        guard library != nil, picked.count > 1, urls.count == 1, let one = presentations.first(where: { $0.standardizedFileURL == urls[0].standardizedFileURL }), picked.contains(one.path) else { return urls }
        return visible.filter { picked.contains($0.path) }
    }
    /// Presentations dropped on a library. Those of another library move; files from elsewhere are copied, so the originals stay where they are.
    func bring(_ urls: [URL], to l: Library) {
        let homes = Set(libraries.map { $0.url.standardizedFileURL.path }), list = urls.filter { $0.pathExtension.lowercased() == "pro" }
        guard !list.isEmpty else { return }
        attempt { for u in list { _ = try homes.contains(u.standardizedFileURL.deletingLastPathComponent().path) ? files.move(u, to: l) : files.duplicate(u, to: l) } }
        if l == library { makeRoom(for: list) }
    }
    func trash(_ urls: [URL]) {
        guard let first = urls.first else { return }
        let one = urls.count == 1, onAir = urls.contains { $0.standardizedFileURL == context.live.slide?.document }
        show.present(.confirm(Confirm(title: one ? "Move “\(first.deletingPathExtension().lastPathComponent)” to the Trash?" : "Move \(urls.count) presentations to the Trash?",
                                      text: (onAir ? "It is on air now. " : "") + "You can put \(one ? "it" : "them") back from the Trash in Finder. Playlists that use \(one ? "it" : "them") will show a missing file.", button: "Move to Trash") { [weak self] in
            self?.attempt { try self!.files.trash(urls) }
        }))
    }
    func reveal(_ urls: [URL]) { NSWorkspace.shared.activateFileViewerSelecting(urls) }
    func newLibrary() { show.present(.name(NameRequest(title: "New library", text: "", button: "Create", hint: "A library is a folder of presentations.") { [weak self] n in self?.attempt { let l = try self!.files.createLibrary(n); self!.source = .library(l.url) } })) }
    func addFolder() {
        let p = NSOpenPanel(); p.canChooseDirectories = true; p.canChooseFiles = false; p.prompt = "Add"; p.message = "Choose a folder with .pro presentations. It stays where it is."
        guard p.runModal() == .OK, let u = p.url else { return }
        attempt { files.addExternal(u); source = .library(u) }
    }
    func rename(_ l: Library) { show.present(.name(NameRequest(title: "Rename library", text: l.name, button: "Rename") { [weak self] n in self?.attempt { let new = try self!.files.renameLibrary(l, to: n); self!.source = .library(new.url) } })) }
    func remove(_ l: Library) {
        let n = context.workspace.presentations(in: l).count
        if l.isExternal {
            show.present(.confirm(Confirm(title: "Remove “\(l.name)” from Amvon?", text: "The folder and its files stay on disk.", button: "Remove") { [weak self] in self?.attempt { self!.files.removeExternal(l) } }))
        } else {
            show.present(.confirm(Confirm(title: "Move library “\(l.name)” to the Trash?", text: n == 0 ? "It is empty." : "\(n) presentation\(n == 1 ? "" : "s") will move with it. You can put the folder back from the Trash in Finder.", button: "Move to Trash") { [weak self] in self?.attempt { try self!.files.trashLibrary(l) } }))
        }
    }

    // MARK: Playlists
    private var lists: Store<Playlist> { context.workspace.playlists }
    var playlists: [Playlist] { lists.items }
    func playlist(_ id: UUID) -> Playlist? { lists.items.first { $0.id == id } }
    var currentPlaylist: Playlist? { if case .playlist(let id)? = source { playlist(id) } else { nil } }
    var folders: [String] { var seen: Set<String> = []; return lists.items.compactMap(\.folder).filter { seen.insert($0).inserted } }
    private func playlistsChanged() {
        objectWillChange.send()
        if case .playlist(let id)? = source, playlist(id) == nil { source = libraries.first.map { .library($0.url) } }
    }
    func update(_ id: UUID, _ f: (inout Playlist) -> Void) { if let i = lists.items.firstIndex(where: { $0.id == id }) { var p = lists.items[i]; f(&p); lists.items[i] = p } }
    @discardableResult func addPlaylist(_ name: String, folder: String? = nil) -> Playlist { var p = Playlist(name: name); p.folder = folder; lists.items.append(p); source = .playlist(p.id); return p }
    func newPlaylist(in folder: String? = nil) { show.present(.name(NameRequest(title: "New playlist", text: Date().formatted(.dateTime.day().month(.wide).year()), button: "Create") { [weak self] in self?.addPlaylist($0, folder: folder) })) }
    func renamePlaylist(_ p: Playlist) { show.present(.name(NameRequest(title: "Rename playlist", text: p.name, button: "Rename") { [weak self] n in self?.update(p.id) { $0.name = n } })) }
    func duplicatePlaylist(_ p: Playlist) {
        var c = p; c.id = UUID(); c.name += " copy"; for i in c.items.indices { c.items[i].id = UUID() }
        let i = lists.items.firstIndex { $0.id == p.id } ?? lists.items.count - 1
        lists.items.insert(c, at: i + 1); source = .playlist(c.id)
    }
    func deletePlaylist(_ p: Playlist) {
        show.present(.confirm(Confirm(title: "Delete playlist “\(p.name)”?", text: "Only the plan is deleted. The presentations stay in their libraries.", button: "Delete") { [weak self] in self?.lists.items.removeAll { $0.id == p.id } }))
    }
    func newFolder(for p: Playlist) { show.present(.name(NameRequest(title: "New playlist folder", text: "", button: "Create", hint: "“\(p.name)” moves into it.") { [weak self] n in self?.update(p.id) { $0.folder = n } })) }
    func renameFolder(_ f: String) { show.present(.name(NameRequest(title: "Rename folder", text: f, button: "Rename") { [weak self] n in guard let self else { return }; for p in self.playlists where p.folder == f { self.update(p.id) { $0.folder = n } } })) }
    func dissolveFolder(_ f: String) { for p in playlists where p.folder == f { update(p.id) { $0.folder = nil } } }
    /// Puts a playlist before another one and into the same folder, or at the end of a folder.
    func movePlaylist(_ id: UUID, before other: UUID?, folder: String?) {
        guard id != other, let from = lists.items.firstIndex(where: { $0.id == id }) else { return }
        var all = lists.items, p = all.remove(at: from); p.folder = folder
        all.insert(p, at: other.flatMap { o in all.firstIndex { $0.id == o } } ?? all.count)
        lists.items = all
    }

    // MARK: Playlist entries
    static func item(_ url: URL) -> PlaylistItem? {
        let name = url.deletingPathExtension().lastPathComponent
        if url.pathExtension.lowercased() == "pro" { return PlaylistItem(name: name, content: .presentation(path: url.standardizedFileURL.path, arrangement: nil)) }
        return MediaFiles.kind(url) == nil ? nil : PlaylistItem(name: name, content: .media(path: url.path))
    }
    /// Adds files before an entry, or at the end. A single presentation dropped on a placeholder fills it.
    @discardableResult func insert(_ urls: [URL], in list: UUID, before item: UUID? = nil, filling: Bool = false) -> Bool {
        let new = urls.compactMap(Self.item)
        guard !new.isEmpty else { return false }
        if filling, let id = item, let p = playlist(list), let old = p.items.first(where: { $0.id == id }), old.content == .placeholder, new.count == 1 {
            update(list) { p in if let i = p.items.firstIndex(where: { $0.id == id }) { p.items[i].content = new[0].content; p.items[i].name = new[0].name } }
        } else { insert(new, in: list, before: item) }
        return true
    }
    func insert(_ new: [PlaylistItem], in list: UUID, before item: UUID? = nil) {
        update(list) { p in p.items.insert(contentsOf: new, at: item.flatMap { id in p.items.firstIndex { $0.id == id } } ?? p.items.count) }
        if source == .playlist(list) { picked = Set(new.map(\.id.uuidString)) }
    }
    func moveItems(_ ids: Set<UUID>, in list: UUID, before item: UUID?) {
        update(list) { p in p.items.move(IndexSet(p.items.indices.filter { ids.contains(p.items[$0].id) }), before: item.flatMap { id in p.items.firstIndex { $0.id == id } } ?? p.items.count) }
    }
    func removeItems(_ ids: Set<UUID>, in list: UUID) { update(list) { $0.items.removeAll { ids.contains($0.id) } }; picked.subtract(ids.map(\.uuidString)) }
    func addHeader(to list: UUID, before: UUID? = nil) {
        show.present(.name(NameRequest(title: "New heading", text: "", button: "Add") { [weak self] in self?.insert([PlaylistItem(name: $0, content: .header(ProColor(0.47, 0.36, 0.72)))], in: list, before: before) }))
    }
    func addPlaceholder(to list: UUID, before: UUID? = nil) {
        show.present(.name(NameRequest(title: "New placeholder", text: "", button: "Add", hint: "Holds a place in the plan until you drop a presentation on it.") { [weak self] in self?.insert([PlaylistItem(name: $0, content: .placeholder)], in: list, before: before) }))
    }
    func addMedia(to list: UUID) {
        let p = NSOpenPanel(); p.allowsMultipleSelection = true; p.allowedContentTypes = [.image, .movie, .audio]; p.prompt = "Add"
        if p.runModal() == .OK { insert(p.urls, in: list) }
    }
    func renameItem(_ i: PlaylistItem, in list: UUID) {
        show.present(.name(NameRequest(title: "Rename entry", text: i.name, button: "Rename") { [weak self] n in self?.update(list) { p in if let k = p.items.firstIndex(where: { $0.id == i.id }) { p.items[k].name = n } } }))
    }
    /// Remembers the arrangement for the playlist entry the document was opened from. False when it was opened by itself.
    func setArrangement(_ id: String?, for d: PresentationDocument) -> Bool {
        guard let p = openPlace, playlist(p.playlist)?.items.contains(where: { $0.id == p.item }) == true else { return false }
        update(p.playlist) { l in if let i = l.items.firstIndex(where: { $0.id == p.item }) { l.items[i].content = .presentation(path: d.url.path, arrangement: id ?? "") } }
        return true
    }

    // MARK: Selecting rows
    /// Plain click selects one row, Command toggles, Shift extends. Returns true for a plain click, which also opens.
    func pick(_ id: String, in order: [String], _ m: NSEvent.ModifierFlags) -> Bool {
        if m.contains(.command) { if picked.contains(id) { picked.remove(id) } else { picked.insert(id) }; anchor = id; return false }
        if m.contains(.shift), let a = anchor.flatMap(order.firstIndex), let b = order.firstIndex(of: id) { picked = Set(order[min(a, b)...max(a, b)]); return false }
        picked = [id]; anchor = id; return true
    }
}
