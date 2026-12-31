import SwiftUI
import Core
import ProFormat
import Render

// MARK: Export
struct ExportPage: View {
    @ObservedObject var model: InterchangeModel
    @State private var all: [(library: String, songs: [URL])] = []
    private var options: Binding<ExportOptions> { model.bind(\.export) }
    private var shown: [(library: String, songs: [URL])] {
        let q = MediaSearch.key(model.exports.search.trimmingCharacters(in: .whitespaces))
        return q.isEmpty ? all : all.map { ($0.library, $0.songs.filter { MediaSearch.key($0.deletingPathExtension().lastPathComponent).contains(q) }) }.filter { !$0.1.isEmpty }
    }
    private var isReady: Bool { model.exports.usesPlaylist ? model.ws.playlists.items.contains { $0.id == model.exports.playlist && !ExportRun.songs(of: $0).isEmpty } : !model.exports.chosen.isEmpty }
    var body: some View {
        Working(job: model.job(.export), model: model) {
            VStack(spacing: 0) {
                PanelHeader("Export", detail: model.exports.usesPlaylist || model.exports.chosen.isEmpty ? nil : "\(model.exports.chosen.count) chosen") { Segments($model.exports.usesPlaylist, [.init(false, "Presentations"), .init(true, "Playlist")]) }
                HStack(spacing: 0) {
                    if model.exports.usesPlaylist { playlists } else { songs }
                    Hairline(vertical: true)
                    choices.frame(width: 320)
                }
                Footer { Text(options.wrappedValue.format.help).font(DS.small).foregroundStyle(DS.ink3).lineLimit(2); Spacer(); Button("Export…") { model.startExport() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction).disabled(!isReady) }
            }
        }.onAppear {
            all = model.ws.libraries.map { ($0.name, model.ws.presentations(in: $0)) }.filter { !$0.1.isEmpty }
            if model.exports.chosen.isEmpty, let u = model.context.documents.current?.url { model.exports.chosen = [u.standardizedFileURL] }
            if model.exports.playlist == nil { model.exports.playlist = model.ws.playlists.items.first?.id }
        }
    }
    private var songs: some View {
        VStack(spacing: 0) {
            TextField("Search", text: $model.exports.search).dsField().padding(DS.Space.m)
            if shown.isEmpty { EmptyState("books.vertical", all.isEmpty ? "No presentations yet" : "Nothing found", hint: all.isEmpty ? "Import or create one first." : "Try another word.") } else {
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 2) {
                        ForEach(shown, id: \.library) { l in
                            let keys = Set(l.songs.map(\.standardizedFileURL)), full = keys.isSubset(of: model.exports.chosen)
                            HStack { SectionLabel(l.library); Button(full ? "None" : "All") { if full { model.exports.chosen.subtract(keys) } else { model.exports.chosen.formUnion(keys) } }.buttonStyle(.ds()) }.padding(.leading, DS.Space.m)
                            ForEach(l.songs, id: \.self) { u in
                                let k = u.standardizedFileURL
                                CheckRow(u.deletingPathExtension().lastPathComponent, isOn: Binding { model.exports.chosen.contains(k) } set: { if $0 { model.exports.chosen.insert(k) } else { model.exports.chosen.remove(k) } })
                            }
                        }
                    }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
                }
            }
        }
    }
    @ViewBuilder private var playlists: some View {
        let list = model.ws.playlists.items
        if list.isEmpty { EmptyState("list.bullet", "No playlists yet", hint: "Make one in the show view.") } else {
            ScrollView { LazyVStack(spacing: 2) { ForEach(list) { p in
                Button { model.exports.playlist = p.id } label: { HStack { Text(p.name).lineLimit(1); Spacer(); Text(plural(p.items.count, "item")).font(DS.small).foregroundStyle(DS.ink3) }.dsRow(selected: model.exports.playlist == p.id) }.buttonStyle(.plain)
            } }.padding(DS.Space.m) }
        }
    }
    private var choices: some View {
        let o = options, f = o.wrappedValue.format
        return ScrollView {
            VStack(alignment: .leading, spacing: DS.Space.xl) {
                VStack(spacing: 2) {
                    SectionLabel("Format").padding(.bottom, DS.Space.xs)
                    ForEach(ExportOptions.Format.allCases, id: \.self) { x in
                        Button { o.wrappedValue.format = x } label: { HStack(spacing: DS.Space.m) { Image(systemName: x.symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 18); Text(x.title); Spacer(); if f == x { Image(systemName: "checkmark").font(DS.small) } }.dsRow(selected: f == x) }.buttonStyle(.plain).accessibilityAddTraits(f == x ? .isSelected : [])
                    }
                }
                if f == .pdf || f == .png || f == .text {
                    VStack(spacing: DS.Space.s) {
                        SectionLabel("Options")
                        if f == .pdf { Field("Slides per page") { Choice("Slides per page", o.perPage, [1, 3, 6, 9, 12].map { ($0, "\($0)") }, look: .pill) } }
                        if f == .png || f == .pdf && o.wrappedValue.perPage == 1 { Field("Width") { Segments(o.width, [.init(1280, "1280"), .init(1920, "1920"), .init(3840, "3840")]) } }
                        if f == .text || f == .pdf && o.wrappedValue.perPage > 1 { Toggle("Group names", isOn: o.groupNames).toggleStyle(.ds) }
                        if f != .text {
                            Toggle("Style of the main screen", isOn: o.usesLook).toggleStyle(.ds).help("As the main screen shows them in the current look, instead of their own style")
                            Toggle("Background pictures", isOn: o.includesMedia).toggleStyle(.ds)
                        }
                        if f == .png { Toggle("Transparent background", isOn: o.transparent).toggleStyle(.ds) }
                        Toggle("Leave out disabled slides", isOn: o.skipsDisabled).toggleStyle(.ds)
                    }
                }
            }.padding(DS.Space.l)
        }
    }
}

// MARK: Missing media
@MainActor final class MediaModel: ObservableObject {
    @Published private(set) var scan: MediaScan?
    @Published private(set) var matches: [String: [MediaSearch.Match]] = [:]
    @Published var chosen: [String: URL] = [:]
    @Published private(set) var searched = 0
    let model: InterchangeModel // both live as long as the app
    init(_ m: InterchangeModel) { model = m }
    private var job: Job { model.job(.media) }
    func scanNow() {
        model.context.documents.saveAll()
        let input = MediaScan.Input(model.ws)
        job.run("Reading presentations") { [self] j in
            let s = try? await offMain { MediaScan.run(input, isCancelled: { Task.isCancelled }, progress: j.reporter) }
            scan = s; matches = [:]; chosen = [:]; searched = 0
            if let q = Launch.option("--query") { DispatchQueue.main.async { self.search(in: [URL(fileURLWithPath: q)]) } }
            return nil
        }
    }
    func search(in folders: [URL]) {
        guard let missing = scan?.missing.map(\.reference), !folders.isEmpty else { return }
        model.options.mediaFolders = folders.map(\.path)
        job.run("Looking through folders") { [self] j in
            let found = try? await offMain { () -> MediaSearch in
                var s = MediaSearch()
                for (i, f) in folders.enumerated() { j.reporter(Progress("Looking through “\(f.lastPathComponent)”", i, folders.count)); s.add(folder: f, isCancelled: { Task.isCancelled }) }
                return s
            }
            guard let found, !Task.isCancelled else { return nil }
            var out: [String: [MediaSearch.Match]] = [:]
            for (i, r) in missing.enumerated() { if i % 10 == 0 { j.show(Progress("Comparing", i, missing.count)) }; if Task.isCancelled { break }; let m = await found.matches(r); if !m.isEmpty { out[MediaScan.key(r.url)] = m } }
            matches = out; searched = found.fileCount
            // Only sure matches are chosen beforehand; the rest is for the user to look at.
            for (k, m) in out where chosen[k] == nil { if let best = m.first, best.quality == .confirmed || best.quality == .sameName && m.count == 1 { chosen[k] = best.url } }
            return nil
        }
    }
    func pickFile(for i: MediaScan.Item) async { if let u = await model.choose("Choose the file for “\(i.name)”").first { chosen[i.id] = u } }
    func relink() {
        guard let s = scan else { return }
        let map = chosen
        job.run("Relinking") { [self] j in let r = await Relinker.apply(map, scan: s, context: model.context) { j.show($0) }; scan = nil; return r }
    }
    func gather() {
        guard let s = scan else { return }
        job.run("Copying media") { [self] j in let r = await Relinker.gather(s, context: model.context) { j.show($0) }; scan = nil; return r }
    }
}
struct MediaPage: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var media: MediaModel
    var body: some View {
        Working(job: model.job(.media), model: model) {
            if let s = media.scan { list(s) } else { EmptyState("photo.badge.exclamationmark", "Look for missing media", hint: "Amvon goes through every presentation, playlist and prop.") { Button("Look") { media.scanNow() }.buttonStyle(.ds(.primary)) } }
        }.onAppear { if media.scan == nil, !model.job(.media).isRunning, model.job(.media).report == nil { media.scanNow() } }
    }
    private func outside(_ s: MediaScan) -> [MediaScan.Item] { let base = MediaScan.key(model.ws.mediaURL) + "/"; return s.items.filter { $0.found.map { !MediaScan.key($0).hasPrefix(base) } ?? false } }
    private func list(_ s: MediaScan) -> some View {
        let missing = s.missing, away = outside(s)
        return VStack(spacing: 0) {
            PanelHeader("Missing media", detail: missing.isEmpty ? nil : "\(missing.count) of \(s.items.count)") {
                if !missing.isEmpty { Button("Search in folders…") { Task { media.search(in: await model.choose("Choose folders to look through", button: "Search", folders: true, files: false, many: true, at: model.options.mediaFolders.first.map { URL(fileURLWithPath: $0) })) } }.buttonStyle(.ds(media.chosen.isEmpty ? .primary : .outline)) }
                IconMenu("ellipsis", "More") {
                    Button("Look again") { media.scanNow() }
                    Button("Gather all media into the workspace") { media.gather() }.disabled(away.isEmpty)
                }
            }
            if missing.isEmpty {
                EmptyState("checkmark.circle", "All media is here", hint: s.items.isEmpty ? "No presentation uses pictures, videos or sounds yet." : away.isEmpty ? "\(plural(s.items.count, "file")), all inside the workspace." : "\(plural(away.count, "file")) of \(s.items.count) are kept outside the workspace.") {
                    if !away.isEmpty { Button("Gather into the workspace") { media.gather() }.buttonStyle(.ds(.outline)).help("Copies \(ByteCountFormatter.string(fromByteCount: away.reduce(0) { $0 + $1.bytes }, countStyle: .file)) into the media folder of Amvon") }
                }
            } else {
                ScrollView { LazyVStack(spacing: 2) { ForEach(missing) { row($0) } }.padding(DS.Space.m) }
                Footer {
                    Text(media.searched > 0 ? "\(plural(media.searched, "file")) looked at, \(plural(media.matches.count, "match", "matches"))" : s.readOnly.isEmpty ? "Choose a folder where the files may be" : "Libraries of ProPresenter are left out: \(s.readOnly.joined(separator: ", "))").font(DS.small).foregroundStyle(DS.ink3).lineLimit(1)
                    Spacer()
                    if !media.chosen.isEmpty { Button("Relink \(media.chosen.count)") { media.relink() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction) }
                }
            }
        }
    }
    private func row(_ i: MediaScan.Item) -> some View {
        let m = media.matches[i.id] ?? [], c = media.chosen[i.id]
        return HStack(spacing: DS.Space.l) {
            FilePicture(url: c, symbol: i.reference.kind.symbol)
            VStack(alignment: .leading, spacing: 2) {
                Text(i.name).lineLimit(1).truncationMode(.middle).help(i.reference.url.path)
                Text(i.uses.count == 1 ? i.uses[0].title : "\(i.uses[0].title) and \(i.uses.count - 1) more").font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).help(i.uses.prefix(20).map(\.title).joined(separator: "\n"))
            }
            Spacer(minLength: DS.Space.m)
            Choice("File to use", current: c.map { u in m.first { $0.url == u }?.quality.title ?? u.lastPathComponent } ?? (m.isEmpty ? "Not found" : plural(m.count, "match", "matches")), symbol: c == nil ? nil : "link", look: .pill) {
                ForEach(m.prefix(20)) { x in Button("\(x.quality.title): \((x.url.path as NSString).abbreviatingWithTildeInPath)") { media.chosen[i.id] = x.url } }
                if !m.isEmpty { Divider() }
                Button("Choose file…") { Task { await media.pickFile(for: i) } }
                if c != nil { Button("Leave as it is") { media.chosen[i.id] = nil } }
            }.fixedSize().help(c?.path ?? "Choose what to link")
        }.padding(.vertical, DS.Space.s).dsRow()
    }
}

// MARK: Backups
struct BackupPage: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var keeper: BackupKeeper
    @State private var selected: URL?
    @State private var parts: [Backups.Part]?
    @State private var chosen: Set<String> = []
    @State private var problem: String?
    @State private var asks = false
    @State private var other: BackupFile?
    private var files: [BackupFile] { (other.map { o in keeper.files.contains(o) ? [] : [o] } ?? []) + keeper.files }
    var body: some View {
        Working(job: model.job(.backups), model: model) {
            VStack(spacing: 0) {
                PanelHeader("Backups", detail: keeper.files.isEmpty ? nil : keeper.files.count.formatted()) {
                    Button("Back up now") { model.backUpNow() }.buttonStyle(.ds(.primary))
                    IconMenu("ellipsis", "More") { Button("Open a backup file…") { Task { await openFile() } }; Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([selected ?? keeper.folder]) }; Button("Backup settings…") { model.context.ui.openWindow("settings") } }
                }
                if files.isEmpty {
                    EmptyState("clock.arrow.circlepath", "No backups yet", hint: model.options.backupSchedule == .off ? "Automatic backups are off. Turn them on in Settings." : "Amvon makes the first one by itself soon.")
                } else {
                    HStack(spacing: 0) {
                        ScrollView { LazyVStack(spacing: 2) { ForEach(files) { row($0) } }.padding(DS.Space.m) }.frame(width: 300)
                        Hairline(vertical: true)
                        preview.frame(maxWidth: .infinity, maxHeight: .infinity)
                    }
                }
            }
        }.task { await keeper.refresh(); if selected == nil { selected = files.first?.url } }
            .task(id: selected) { await compare() }
    }
    private func row(_ b: BackupFile) -> some View {
        Button { selected = b.url } label: {
            HStack { VStack(alignment: .leading, spacing: 2) { Text(b.created.formatted(date: .abbreviated, time: .shortened)); Text(b == other ? "From a file" : b.manifest.kind.title).font(DS.small).foregroundStyle(DS.ink3) }; Spacer(); Text(b.size).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit() }.padding(.vertical, DS.Space.s).dsRow(selected: selected == b.url)
        }.buttonStyle(.plain).contextMenu { Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([b.url]) }; if b != other { Button("Move to Trash") { keeper.delete(b); if selected == b.url { selected = files.first?.url } } } }.accessibilityAddTraits(selected == b.url ? .isSelected : [])
    }
    private func compare() async {
        parts = nil; chosen = []; problem = nil
        guard let u = selected, let b = files.first(where: { $0.url == u }) else { return }
        let root = model.ws.root
        do { let p = try await offMain { try Backups.compare(b, with: root) }; if Task.isCancelled { return }; parts = p; chosen = Set(p.filter(\.differs).map(\.id)) } catch { problem = error.localizedDescription }
    }
    private func openFile() async {
        guard let u = await model.choose("Choose an Amvon backup", extensions: [Backups.fileExtension]).first else { return }
        do { other = try await offMain { try Backups.open(u) }; selected = u } catch { var r = Report("Backup"); r.add(.failed, u.lastPathComponent, error.localizedDescription); model.job(.backups).report = r }
    }
    @ViewBuilder private var preview: some View {
        if let problem { EmptyState("exclamationmark.triangle", "This backup cannot be read", hint: problem) }
        else if let parts {
            if !parts.contains(where: \.differs) { EmptyState("equal.circle", "Nothing to restore", hint: "Everything in this backup is the same as now.") } else {
                VStack(spacing: 0) {
                    ScrollView {
                        VStack(spacing: DS.Space.s) {
                            SectionLabel("What to put back")
                            ForEach(parts.filter(\.differs)) { p in
                                CheckRow(p.title, detail: words(p), symbol: p.symbol, isOn: Binding { chosen.contains(p.id) } set: { if $0 { chosen.insert(p.id) } else { chosen.remove(p.id) } }).help((p.missing.prefix(15) + p.changed.prefix(15)).joined(separator: "\n"))
                            }
                            let same = parts.filter { !$0.differs }.map { $0.title.lowercased(with: nil) }
                            if !same.isEmpty { Text("The same as now: \(same.joined(separator: ", "))").font(DS.small).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, alignment: .leading).padding(DS.Space.m) }
                        }.padding(DS.Space.l)
                    }
                    Footer { Text("Newer files stay").font(DS.small).foregroundStyle(DS.ink3); Spacer(); Button("Restore…") { asks = true }.buttonStyle(.ds(.outline)).disabled(chosen.isEmpty) }
                }.confirmationDialog("Put back what you chose?", isPresented: $asks) { Button("Restore") { restore() }; Button("Cancel", role: .cancel) {} } message: { Text("The present state is backed up first, so you can return to it.") }
            }
        } else if selected != nil { Text("Comparing").font(DS.small).foregroundStyle(DS.ink3) }
    }
    private func words(_ p: Backups.Part) -> String { p.id.hasPrefix("Settings/") ? (p.missing.isEmpty ? "differs" : "missing now") : [p.missing.isEmpty ? nil : "\(p.missing.count) missing now", p.changed.isEmpty ? nil : "\(p.changed.count) changed"].compactMap { $0 }.joined(separator: ", ") }
    private func restore() {
        guard let u = selected, let b = files.first(where: { $0.url == u }) else { return }
        let p = chosen
        model.job(.backups).run("Restoring") { j in let r = await keeper.restore(b, parts: p) { j.show($0) }; await compare(); return r }
    }
}

// MARK: Settings
struct InterchangeSettingsPage: View {
    @ObservedObject var model: InterchangeModel
    var body: some View {
        let o = model.options
        VStack(alignment: .leading, spacing: DS.Space.xxl) {
            VStack(spacing: DS.Space.m) {
                SectionLabel("Automatic backups")
                Field("How often") { Segments(model.bind(\.backupSchedule), InterchangeSettings.Schedule.allCases.map { .init($0, $0.title) }) }
                if o.backupSchedule != .off { Field("Keep the last") { Counter("Automatic backups to keep", model.bind(\.backupLimit), in: 1...100) } }
                Toggle("Include pictures, videos and sounds", isOn: model.bind(\.backupIncludesMedia)).toggleStyle(.ds)
                Field("Folder") {
                    Choice("Folder for backups", current: o.backupFolder.map { ($0 as NSString).abbreviatingWithTildeInPath } ?? "Inside the workspace", symbol: "folder", look: .pill) {
                        Button("Inside the workspace") { model.options.backupFolder = nil }
                        Button("Choose folder…") { Task { if let u = await model.choose("Choose a folder for backups, best on another disk", folders: true, files: false).first { model.options.backupFolder = u.path } } }
                    }.frame(maxWidth: 320, alignment: .trailing)
                }
                HStack { Text("A backup is made only when something changed, and never while the audience output is on.").font(DS.small).foregroundStyle(DS.ink3); Spacer(minLength: 0) }
                HStack { Button("Show backups") { model.open(.backups) }.buttonStyle(.ds(.outline)); Spacer() }
            }
            VStack(spacing: DS.Space.m) {
                SectionLabel("New presentations")
                Field("Library") { LibraryMenu(model: model).fixedSize() }
                Field("Style of imported text") { ThemeMenu(model: model, choice: model.bind(\.lyricTheme)).fixedSize() }
            }
        }.task { await model.loadThemes() }
    }
}
