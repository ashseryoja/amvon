import AppKit
import Core
import ProFormat
import Render
import SwiftUI
import UniformTypeIdentifiers

/// Search on top, then libraries and playlists, then what is in the chosen one.
struct Sidebar: View {
    @ObservedObject var library: LibraryModel
    let show: ShowModel
    @FocusState private var searching: Bool
    @State private var height: Double
    @State private var cursor = ListCursor<URL>()
    init(library: LibraryModel, show: ShowModel) { self.library = library; self.show = show; _height = State(initialValue: show.options.sourcesHeight) }
    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: DS.Space.s) {
                Image(systemName: "magnifyingglass").font(DS.small).foregroundStyle(DS.ink3)
                TextField("Search songs and words", text: $library.query).textFieldStyle(.plain).font(DS.body).focused($searching)
                    .moves($cursor, in: library.hits.map(\.url)).onChange(of: library.query) { cursor.reset() }
                    .onSubmit { if let u = cursor.row(in: library.hits.map(\.url)), let h = library.hits.first(where: { $0.url == u }) { library.open(h); library.query = ""; searching = false } }.onExitCommand { library.query = ""; searching = false }
                if !library.query.isEmpty { IconButton("xmark", "Clear search", size: 28) { library.query = "" } }
            }.padding(.horizontal, DS.Space.l).frame(height: 44)
            Hairline()
            if library.query.isEmpty {
                ScrollView { SourceList(library: library).padding(DS.Space.s) }.frame(height: height)
                Hairline().overlay { ResizeGap($height, in: 90...520, vertical: false).offset(y: 0) }.zIndex(1)
                ContentList(library: library, show: show).frame(maxHeight: .infinity)
            } else { SearchResults(library: library, cursor: cursor.row(in: library.hits.map(\.url))) }
        }
        .onReceive(library.focusSearch) { searching = true }
        .onChange(of: height) { show.options.sourcesHeight = $1 }
    }
}

private struct SourceList: View {
    @ObservedObject var library: LibraryModel
    @State private var target: String?
    @State private var mark: DropMark?
    var body: some View {
        LazyVStack(alignment: .leading, spacing: 2) {
            head("Libraries") { Button("New library…") { library.newLibrary() }; Button("Add folder…") { library.addFolder() } }
            ForEach(library.libraries) { l in
                row(l.name, l.isExternal ? "externaldrive" : "folder", .library(l.url), count: nil)
                    .onDrop(of: [.fileURL], isTargeted: aim(l.url.path)) { p in take(p) { library.bring($0, to: l) } }
                    .contextMenu {
                        Button("New presentation…") { library.source = .library(l.url); library.newPresentation() }
                        Button("Show in Finder") { library.reveal([l.url]) }
                        if !l.isExternal { Button("Rename…") { library.rename(l) } }
                        Divider()
                        Button(l.isExternal ? "Remove from list…" : "Move to Trash…", role: .destructive) { library.remove(l) }
                    }
            }
            head("Playlists") { Button("New playlist…") { library.newPlaylist() } }.padding(.top, DS.Space.m)
            if library.playlists.isEmpty { Text("Plan a service: songs, clips and headings in order.").font(DS.small).foregroundStyle(DS.ink3).padding(.horizontal, DS.Space.m).fixedSize(horizontal: false, vertical: true) }
            ForEach(library.playlists.filter { $0.folder == nil }) { playlist($0) }
            ForEach(library.folders, id: \.self) { f in
                let closed = library.closedFolders.contains(f)
                Button { if closed { library.closedFolders.remove(f) } else { library.closedFolders.insert(f) } } label: {
                    HStack(spacing: DS.Space.s) { Image(systemName: closed ? "chevron.right" : "chevron.down").font(DS.text(9, .medium)).frame(width: 14); Text(f).lineLimit(1) }.dsRow()
                }.buttonStyle(.plain).help(f)
                    .rowDrop("folder " + f, of: [DropTypes.row], mark: $mark) { _, _ in if case .playlist? = library.dragged { .onto("folder " + f) } else { nil } } drop: { _, m in
                        guard case .playlist(let id)? = library.dragged else { return false }
                        library.movePlaylist(id, to: m, folder: f); return true
                    }
                    .contextMenu { Button("New playlist here…") { library.newPlaylist(in: f) }; Button("Rename folder…") { library.renameFolder(f) }; Button("Remove folder, keep playlists") { library.renameFolder(f, to: nil) } }
                if !closed { ForEach(library.playlists.filter { $0.folder == f }) { playlist($0).padding(.leading, DS.Space.l) } }
            }
        }
    }
    private func head<M: View>(_ t: String, @ViewBuilder _ menu: () -> M) -> some View {
        HStack { SectionLabel(t); IconMenu("plus", "Add to \(t.lowercased())", size: 28, items: menu) }.padding(.leading, DS.Space.m).padding(.trailing, DS.Space.xs)
    }
    private func playlist(_ p: Playlist) -> some View {
        row(p.name, "list.bullet.rectangle", .playlist(p.id), count: p.items.count)
            .onDrag { library.dragged = .playlist(p.id); return DraggedRow.playlist(p.id).provider }
            // Another playlist goes beside this one; songs, media and entries of other playlists go into it.
            .rowDrop(p.id.uuidString, of: DropTypes.files + [DropTypes.row], mark: $mark) { i, gap in
                if i.hasItemsConforming(to: DropTypes.files) { return .onto(gap.row) }
                switch library.dragged { case .playlist(let id)?: return id == p.id ? nil : gap; case .entries(_, let from)?: return from == p.id ? nil : .onto(gap.row); case nil: return nil }
            } drop: { i, m in
                if i.hasItemsConforming(to: DropTypes.files) { return take(i.itemProviders(for: DropTypes.files)) { library.insert($0, in: p.id) } }
                switch library.dragged {
                case .playlist(let id)?: library.movePlaylist(id, to: m, folder: p.folder)
                case .entries(let ids, let from)?: library.moveItems(ids, from: from, to: p.id, copying: NSEvent.modifierFlags.contains(.option))
                case nil: return false
                }
                return true
            }
            .contextMenu {
                Button("Rename…") { library.renamePlaylist(p) }; Button("Duplicate") { library.duplicatePlaylist(p) }
                Menu("Move to folder") {
                    if p.folder != nil { Button("No folder") { library.movePlaylist(p.id, toFolder: nil) } }
                    ForEach(library.folders.filter { $0 != p.folder }, id: \.self) { f in Button(f) { library.movePlaylist(p.id, toFolder: f) } }
                    Divider(); Button("New folder…") { library.newFolder(for: p) }
                }
                Divider(); Button("Delete…", role: .destructive) { library.deletePlaylist(p) }
            }
    }
    private func row(_ name: String, _ symbol: String, _ s: LibraryModel.Source, count: Int?) -> some View {
        Button { library.choose(s) } label: {
            HStack(spacing: DS.Space.m) { Image(systemName: symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 16); Text(name).lineLimit(1); Spacer(minLength: 0); if let count { Text("\(count)").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink3) } }.dsRow(selected: library.source == s)
                .overlay { if target == key(s) { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line3) } }
        }.buttonStyle(.plain).help(name).accessibilityAddTraits(library.source == s ? .isSelected : [])
    }
    private func key(_ s: LibraryModel.Source) -> String { switch s { case .library(let u): u.path; case .playlist(let i): i.uuidString } }
    private func aim(_ k: String) -> Binding<Bool> { Binding { target == k } set: { target = $0 ? k : target == k ? nil : target } }
    private func take(_ p: [NSItemProvider], _ f: @escaping ([URL]) -> Void) -> Bool { DropTypes.load(p) { u, m, _ in let all = library.dropped(u) + m.map { URL(fileURLWithPath: $0.path) }; if !all.isEmpty { f(all) } }; return true }
}

private struct ContentList: View {
    @ObservedObject var library: LibraryModel
    @ObservedObject var show: ShowModel
    var body: some View {
        VStack(spacing: 0) {
            if let p = library.currentPlaylist {
                HStack(spacing: 0) { SectionLabel("\(p.name) · \(p.items.count)").lineLimit(1); IconMenu("plus", "Add to playlist", size: 28) { AddToPlaylist(library: library, list: p.id, before: nil) } }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.s).padding(.top, DS.Space.xs)
                if p.items.isEmpty {
                    EmptyState("text.badge.plus", "Empty plan", hint: "Drag presentations and media here.") { Button("Add presentations") { show.present(.pick(playlist: p.id, before: nil)) }.buttonStyle(.ds(.outline)) }
                        .contentShape(.rect).onDrop(of: [.fileURL, DropTypes.media], isTargeted: nil) { pr in DropTypes.load(pr) { u, m, _ in library.insert(library.dropped(u) + m.map { URL(fileURLWithPath: $0.path) }, in: p.id) }; return true }
                } else { PlaylistRows(library: library, show: show, list: p) }
            } else if let l = library.library {
                HStack(spacing: 0) { SectionLabel("\(l.name) · " + (library.filter.isEmpty ? "" : "\(library.visible.count) of ") + "\(library.presentations.count)").lineLimit(1); IconButton("plus", "New presentation", size: 28) { library.newPresentation() } }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.s).padding(.top, DS.Space.xs)
                if library.presentations.isEmpty { EmptyState("music.note.list", "Empty library", hint: "Create a presentation, or put .pro files into this folder.") { Button("New presentation") { library.newPresentation() }.buttonStyle(.ds(.outline)) } }
                else {
                    Group {
                        if library.visible.isEmpty {
                            EmptyState("magnifyingglass", "Nothing found", hint: "No name in “\(l.name)” contains “\(library.filter)”.") {
                                Button("Search words everywhere") { let words = library.filter; library.filter = ""; library.query = words; library.focusSearch.send() }.buttonStyle(.ds(.outline))
                            }
                        } else { PresentationRows(library: library, show: show) }
                    }.onDrop(of: [.fileURL], isTargeted: nil) { p in DropTypes.load(p) { u, _, _ in if let l = library.library { library.bring(u, to: l) } }; return true }
                    Hairline()
                    NameFilter(library: library)
                }
            } else { EmptyState("folder", "No library", hint: "Create a library first.") { Button("New library") { library.newLibrary() }.buttonStyle(.ds(.outline)) } }
        }
    }
}
/// At the foot of a library: narrows its list by name.
private struct NameFilter: View {
    @ObservedObject var library: LibraryModel
    @FocusState private var focused: Bool
    var body: some View {
        HStack(spacing: DS.Space.s) {
            Image(systemName: "line.3.horizontal.decrease").font(DS.small).foregroundStyle(library.filter.isEmpty ? DS.ink3 : DS.ink)
            TextField("Filter by name", text: $library.filter).textFieldStyle(.plain).font(DS.body).focused($focused)
                .onSubmit { if let u = library.visible.first { library.picked = [u.path]; library.open(u); focused = false } }
                .onExitCommand { library.filter = ""; focused = false }
                .help("Shows only the presentations of this library with these words in their name. Return opens the first one.")
            if !library.filter.isEmpty { IconButton("xmark", "Clear filter", size: 28) { library.filter = "" } }
        }.padding(.horizontal, DS.Space.l).frame(height: 40).contentShape(.rect).onTapGesture { focused = true }
            .onReceive(library.focusFilter) { focused = true }
    }
}
private struct PresentationRows: View {
    @ObservedObject var library: LibraryModel
    /// Which presentation is open and which is on air: all that a row shows of the slides.
    private struct Marks: Equatable { var open: URL?, live: URL?, announced: URL? }
    @StateObject private var marks: Part<Marks>
    init(library: LibraryModel, show: ShowModel) {
        self.library = library
        _marks = StateObject(wrappedValue: Part(show) { s in Marks(open: s.document?.url.standardizedFileURL, live: (s.liveElsewhere ?? (s.liveID == nil ? nil : s.document?.url))?.standardizedFileURL, announced: s.announcedURL?.standardizedFileURL) })
    }
    var body: some View {
        let order = library.visible.map(\.path)
        ScrollViewReader { proxy in
            ScrollView { LazyVStack(spacing: 2) { ForEach(library.visible, id: \.path) { u in
                Button { if library.pick(u.path, in: order, NSEvent.modifierFlags) { library.open(u) } } label: { row(u) }.buttonStyle(.plain)
                    .onDrag { NSItemProvider(object: u as NSURL) }
                    .contextMenu { PresentationMenu(library: library, urls: library.picked.contains(u.path) ? library.visible.filter { library.picked.contains($0.path) } : [u]) }.id(u.path)
            } }.padding(DS.Space.s) }
                .onChange(of: library.picked) { if $1.count == 1, let p = $1.first { proxy.scrollTo(p) } }
                // The song found with the filter stays in sight when the whole list comes back.
                .onChange(of: library.filter) { if $1.isEmpty, library.picked.count == 1, let p = library.picked.first { DispatchQueue.main.async { proxy.scrollTo(p, anchor: .center) } } }
        }
    }
    private func row(_ u: URL) -> some View {
        let here = u.standardizedFileURL
        return HStack(spacing: DS.Space.s) {
            Text(u.deletingPathExtension().lastPathComponent).lineLimit(1).truncationMode(.middle).help(u.deletingPathExtension().lastPathComponent); Spacer(minLength: 0)
            AirMarks(live: marks.value.live == here, announced: marks.value.announced == here, isAnnouncement: library.announcements.contains(here))
        }.dsRow(selected: library.picked.contains(u.path) || (library.picked.isEmpty && marks.value.open == here))
    }
}
/// At the end of a row: a megaphone for announcements, and in red what is on the screen.
struct AirMarks: View {
    let live: Bool, announced: Bool, isAnnouncement: Bool
    var body: some View {
        if announced || isAnnouncement {
            let t = announced ? "On air as an announcement" : "Announcement: plays over the main slides"
            Image(systemName: announced ? "megaphone.fill" : "megaphone").font(DS.caption).foregroundStyle(announced ? DS.live : DS.ink3).help(t).accessibilityLabel(t)
        }
        if live { Circle().fill(DS.live).frame(width: 7, height: 7).help("On air").accessibilityLabel("On air") }
    }
}
struct PresentationMenu: View {
    let library: LibraryModel, urls: [URL]
    var body: some View {
        if urls.count == 1 { Button("Open") { library.open(urls[0]) }; Button("Rename…") { library.rename(urls[0]) } }
        LayerChoice(library: library, urls: urls)
        Divider()
        if urls.count == 1 { PasteButton("Paste slides at the end") { if library.open(urls[0]) { library.show.pasteAtEnd() } } }
        Button("Duplicate") { library.duplicate(urls) }
        Menu("Move to library") { ForEach(library.libraries.filter { l in !urls.allSatisfy { $0.deletingLastPathComponent().standardizedFileURL == l.url.standardizedFileURL } }) { l in Button(l.name) { library.move(urls, to: l) } } }
        Menu("Add to playlist") { if library.playlists.isEmpty { Text("No playlists yet") }; ForEach(library.playlists) { p in Button(p.name) { library.insert(urls, in: p.id) } } }
        Button("Show in Finder") { library.reveal(urls) }
        Divider()
        Button("Move to Trash…", role: .destructive) { library.trash(urls) }
    }
}
struct AddToPlaylist: View {
    let library: LibraryModel, list: UUID, before: UUID?
    var body: some View {
        Button("Presentations…") { library.show.present(.pick(playlist: list, before: before)) }
        Button("Media…") { library.addMedia(to: list, before: before) }
        Button("Heading…") { library.addHeader(to: list, before: before) }
        Button("Placeholder…") { library.addPlaceholder(to: list, before: before) }
    }
}
private struct PlaylistRows: View {
    @ObservedObject var library: LibraryModel
    @ObservedObject var runner: PlaylistRunner
    @ObservedObject var show: ShowModel
    let list: Playlist
    @State private var mark: DropMark?
    init(library: LibraryModel, show: ShowModel, list: Playlist) { self.library = library; runner = library.runner; self.show = show; self.list = list }
    var body: some View {
        ScrollViewReader { proxy in
            ScrollView { LazyVStack(spacing: 2) { ForEach(list.items) { i in row(i).id(i.id.uuidString) } }.padding(DS.Space.s) }
                .onChange(of: library.picked) { if $1.count == 1, let id = $1.first { proxy.scrollTo(id) } }
                .onAppear { if library.picked.count == 1, let id = library.picked.first { proxy.scrollTo(id, anchor: .center) } }
        }
        // Everything beside the rows means the end of the plan.
        .contentShape(.rect).onDrop(of: types, isTargeted: Binding { false } set: { on in if let last = list.items.last?.id.uuidString { if on { mark = .after(last) } else if mark == .after(last) { mark = nil } } }) { take($0, at: nil) }
    }
    private func row(_ i: PlaylistItem) -> some View {
        let id = i.id.uuidString, place = PlaylistRunner.Place(playlist: list.id, item: i.id), file = library.context.locate(i)
        let isFile = switch i.content { case .presentation, .media: true; case .header, .placeholder: false }
        return Button { if library.pick(id, in: list.items.map(\.id.uuidString), NSEvent.modifierFlags) { library.open(i, in: list.id) } } label: {
            PlaylistRow(item: i, selected: library.picked.contains(id), open: runner.open == place, shown: runner.shown?.item == i.id && (show.context.live.slide != nil || runner.isBetweenPresentations),
                        announced: runner.announced?.item == i.id && show.announcedURL != nil, isAnnouncement: file.map(library.isAnnouncement) ?? false, isMissing: isFile && file == nil)
        }.buttonStyle(.plain).help(i.name)
            .onDrag { let d = DraggedRow.entries(library.picked.contains(id) ? Set(library.picked.compactMap(UUID.init)) : [i.id], playlist: list.id); library.dragged = d; return d.provider }
            .rowDrop(id, of: types, mark: $mark) { d, gap in
                if d.hasItemsConforming(to: DropTypes.files) { return i.content == .placeholder ? .onto(id) : gap }
                if case .entries? = library.dragged { return gap } else { return nil }
            } drop: { take($0.itemProviders(for: types), at: $1) }
            .contextMenu { menu(i) }
    }
    private let types = DropTypes.files + [DropTypes.row]
    /// Files are added, entries of this plan move. Without a mark they go to the end.
    private func take(_ p: [NSItemProvider], at mark: DropMark?) -> Bool {
        let row = mark.flatMap { UUID(uuidString: $0.row) }, before = if case .after(_)? = mark { row.flatMap { library.entry(after: $0, in: list.id) } } else { row }
        if p.contains(where: { $0.hasItemConformingToTypeIdentifier(UTType.fileURL.identifier) || $0.hasItemConformingToTypeIdentifier(DragKind.mediaItem) }) {
            DropTypes.load(p) { u, m, _ in library.insert(library.dropped(u) + m.map { URL(fileURLWithPath: $0.path) }, in: list.id, before: before, filling: mark != nil && mark == row.map { .onto($0.uuidString) }) }; return true
        }
        guard case .entries(let ids, let from)? = library.dragged, from == list.id else { return false }
        library.moveItems(ids, in: list.id, before: before); return true
    }
    @ViewBuilder private func menu(_ i: PlaylistItem) -> some View {
        let ids: Set<UUID> = library.picked.contains(i.id.uuidString) ? Set(library.picked.compactMap(UUID.init)) : [i.id]
        Button("Rename…") { library.renameItem(i, in: list.id) }
        if case .presentation = i.content, let file = library.context.locate(i) {
            PasteButton("Paste slides at the end") { library.open(i, in: list.id); if show.document?.url.standardizedFileURL == file.standardizedFileURL { show.pasteAtEnd() } }
            Button("Show in Finder") { library.reveal([file]) }
            LayerChoice(library: library, urls: list.items.compactMap { if ids.contains($0.id), case .presentation = $0.content { library.context.locate($0) } else { nil } })
            Divider()
        }
        if case .media(let path) = i.content, let m = show.binItem(path) { MediaChoiceMenu(m) { show.changeBin([path], $0) }; Divider() }
        if case .header(let c) = i.content { Menu("Colour") { ForEach(show.context.workspace.groupColors.items, id: \.self) { g in Button { library.setColor(g.color, of: i, in: list.id) } label: { Label { Text(g.name) } icon: { if g.color == c { Image(systemName: "checkmark") } else { swatch(g.color) } } } } } }
        Menu("Insert before") { AddToPlaylist(library: library, list: list.id, before: i.id) }
        Divider()
        Button(ids.count > 1 ? "Remove \(ids.count) entries" : "Remove from playlist", role: .destructive) { library.removeItems(ids, in: list.id) }
    }
}
private struct PlaylistRow: View {
    let item: PlaylistItem, selected: Bool, open: Bool, shown: Bool, announced: Bool, isAnnouncement: Bool, isMissing: Bool
    var body: some View {
        if case .header(let c) = item.content {
            HStack(spacing: DS.Space.s) { Capsule().fill(c.ui).frame(width: 3, height: 14); Text(item.name).font(DS.caption.weight(.medium)).foregroundStyle(DS.ink2).lineLimit(1); Spacer(minLength: 0) }
                .padding(.horizontal, DS.Space.m).frame(minHeight: 28).background(selected ? DS.selected : .clear, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).contentShape(.rect)
        } else {
            HStack(spacing: DS.Space.m) {
                Image(systemName: symbol).font(DS.small).foregroundStyle(isMissing ? DS.warn : DS.ink3).frame(width: 16)
                Text(item.name).foregroundStyle(isPlaceholder || isMissing ? DS.ink3 : selected || open ? DS.ink : DS.ink2).italic(isPlaceholder).lineLimit(1)
                Spacer(minLength: 0)
                if isMissing { Text("Missing").font(DS.caption).foregroundStyle(DS.warn) }
                AirMarks(live: shown, announced: announced, isAnnouncement: isAnnouncement)
            }.dsRow(selected: selected || open)
        }
    }
    private var isPlaceholder: Bool { item.content == .placeholder }
    private var symbol: String {
        if isMissing { return "questionmark.folder" }
        switch item.content {
        case .header, .placeholder: return "circle.dashed"; case .presentation: return "rectangle.on.rectangle"
        case .media(let p): return switch MediaItem.Kind.of(URL(fileURLWithPath: p)) { case .audio: "speaker.wave.2"; case .video: "film"; default: "photo" }
        }
    }
}
private struct SearchResults: View {
    @ObservedObject var library: LibraryModel
    /// The row Return opens.
    let cursor: URL?
    var body: some View {
        if library.hits.isEmpty {
            EmptyState("magnifyingglass", library.isIndexing ? "Reading songs" : "Nothing found", hint: library.isIndexing ? "Results appear as soon as the words are read." : "Try fewer words.")
        } else {
            ScrollViewReader { proxy in
                ScrollView { LazyVStack(spacing: 2) {
                    SectionLabel("\(library.hits.count) found").padding(DS.Space.s)
                    ForEach(library.hits) { h in
                        Button { library.open(h) } label: {
                            VStack(alignment: .leading, spacing: 2) {
                                HStack { Text(h.name).foregroundStyle(DS.ink).lineLimit(1); Spacer(minLength: 0); if let s = h.slide { Text("Slide \(s)").font(DS.caption).foregroundStyle(DS.ink3) } }
                                if let s = h.snippet { Text(s).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1) }
                            }.padding(.vertical, 5).dsRow(selected: cursor == h.url)
                        }.buttonStyle(.plain).help(h.name).onDrag { NSItemProvider(object: h.url as NSURL) }.contextMenu { PresentationMenu(library: library, urls: [h.url]) }.id(h.url)
                    }
                }.padding(DS.Space.s) }.onChange(of: cursor) { if let u = $1 { proxy.scrollTo(u) } }
            }
        }
    }
}
