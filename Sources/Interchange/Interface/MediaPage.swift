import SwiftUI
import Core
import ProFormat
import Render

/// Media files the workspace refers to but that are not where they were, and where they may be now.
@MainActor final class MediaModel: ObservableObject {
    @Published private(set) var scan: MediaScan?
    @Published private(set) var matches: [String: [MediaSearch.Match]] = [:]
    @Published var chosen: [String: URL] = [:]
    @Published private(set) var searched = 0
    let model: InterchangeModel // both live as long as the app
    init(_ m: InterchangeModel) { model = m }
    private var job: Job { model.job(.media) }
    /// What was found is out of date: nothing was looked for yet, or files were linked since. Not when somebody stopped the search.
    private var isStale = true
    /// The list is on the screen without anything to show.
    func scanIfStale() { if isStale, !job.isRunning, job.report == nil { scanNow() } }
    func scanNow() {
        isStale = false; model.context.documents.saveAll()
        let input = MediaScan.Input(model.ws)
        job.run("Reading presentations") { [self] j in
            let s = try? await offMain { let s = MediaScan.run(input, isCancelled: { Task.isCancelled }, progress: j.reporter); try Task.checkCancellation(); return s }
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
        job.run("Relinking") { [self] j in let r = await Relinker.apply(map, scan: s, context: model.context) { j.show($0) }; scan = nil; isStale = true; return r }
    }
    func gather() {
        guard let s = scan else { return }
        job.run("Copying media") { [self] j in let r = await Relinker.gather(s, context: model.context) { j.show($0) }; scan = nil; isStale = true; return r }
    }
}
struct MediaPage: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var media: MediaModel
    var body: some View {
        Working(job: model.job(.media), model: model) {
            if let s = media.scan { list(s) } else { EmptyState("photo.badge.exclamationmark", "Look for missing media", hint: "Amvon goes through every presentation, playlist and prop.") { Button("Look") { media.scanNow() }.buttonStyle(.ds(.primary)) }.onAppear { media.scanIfStale() } }
        }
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
