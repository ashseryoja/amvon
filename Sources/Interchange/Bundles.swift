import Foundation
import Core
import ProFormat

/// Contents of an Amvon bundle: a ZIP with this list as `manifest.json`, presentations unchanged, media and themes beside them.
struct BundleManifest: Codable, Sendable {
    struct Song: Codable, Sendable { var path: String, library: String }
    struct Media: Codable, Sendable { var path: String, original: String, bytes: Int64 }
    static let format = "amvon-bundle", current = 1
    var format = Self.format, version = Self.current
    var name: String
    var created = Date()
    var presentations: [Song] = [], media: [Media] = [], themes: [String] = []
    init(name: String) { self.name = name }
    /// Paths of presentations and media in these lists are paths inside the bundle.
    var playlists: [Playlist] = [], macros: [MacroSpec] = [], timers: [TimerSpec] = [], messages: [MessageSpec] = [], props: [PropSpec] = [], clearGroups: [ClearGroupSpec] = []
}

public enum Bundles {
    public static let fileExtension = "amvonbundle"
    /// Also opened: archives other programs make of `.pro` files and their media.
    static let extensions = [fileExtension, "probundle", "proplaylist"]

    // MARK: Writing
    /// Everything about the workspace a bundle may need, taken on the main thread.
    public struct Source: Sendable {
        var name: String, songs: [(url: URL, library: String)], playlist: Playlist?, themes: [String]
        var macros: [MacroSpec], timers: [TimerSpec], messages: [MessageSpec], props: [PropSpec], clearGroups: [ClearGroupSpec], mediaFolder: URL, themesFolder: URL
        @MainActor public init(name: String, songs: [URL], playlist: Playlist? = nil, themes: [String] = [], workspace ws: Workspace) {
            self.name = name; self.playlist = playlist
            var all = songs
            for i in playlist?.items ?? [] { if case .presentation(let p, _) = i.content { all.append(URL(fileURLWithPath: p)) } }
            var seen: Set<URL> = []
            self.songs = all.map(\.standardizedFileURL).filter { seen.insert($0).inserted }.map { ($0, $0.deletingLastPathComponent().lastPathComponent) }
            self.themes = themes; macros = ws.macros.items; timers = ws.timers.items; messages = ws.messages.items; props = ws.props.items; clearGroups = ws.clearGroups.items; mediaFolder = ws.mediaURL; themesFolder = ws.themesURL
        }
    }
    public static func write(_ s: Source, to url: URL, progress: (Progress) -> Void = { _ in }) throws -> Report {
        var report = Report("Export “\(s.name)”"), m = BundleManifest(name: s.name)
        let zip = try ZipWriter(url)
        do {
            var media: [String: String] = [:], used: Set<String> = [], missing: Set<String> = [], uses: [String: [String: Int]] = [:], packed: [URL: String] = [:], queue: [(URL, String)] = []
            func unique(_ folder: String, _ file: String) -> String {
                let stem = (FileName.safe(file) as NSString).deletingPathExtension, ext = (file as NSString).pathExtension
                var p = "\(folder)/\(stem)" + (ext.isEmpty ? "" : ".\(ext)"), n = 2
                while !used.insert(p.precomposedStringWithCanonicalMapping.lowercased()).inserted { p = "\(folder)/\(stem) \(n)" + (ext.isEmpty ? "" : ".\(ext)"); n += 1 }
                return p
            }
            func addMedia(_ u: URL) -> String? {
                let key = u.absoluteString
                if let p = media[key] { return p }
                guard u.isFileURL else { return nil }
                guard let file = Exporter.resolve(u, mediaFolder: s.mediaFolder) else { missing.insert(u.lastPathComponent); return nil }
                let real = file.standardizedFileURL, p = packed[real] ?? unique("Media", file.lastPathComponent)
                if packed[real] == nil { packed[real] = p; queue.append((real, p)) }
                m.media.append(.init(path: p, original: key, bytes: Int64((try? file.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? 0)))
                media[key] = p
                return p
            }
            var songs: [URL: String] = [:]
            for (i, x) in s.songs.enumerated() {
                try Task.checkCancellation(); progress(Progress("Collecting presentations", i, s.songs.count))
                guard let d = try? Data(contentsOf: x.url), let p = try? ProPresentation(data: d) else { report.add(.failed, x.url.deletingPathExtension().lastPathComponent, "The file is missing or damaged, so it is not in the bundle."); continue }
                let path = unique("Presentations/\(FileName.safe(x.library))", x.url.lastPathComponent)
                try zip.add(d, as: path)
                m.presentations.append(.init(path: path, library: x.library)); songs[x.url] = path
                for r in MediaLink.references(in: p) where r.kind != .other { _ = addMedia(r.url) }
                ProPresenterConfig.macroUses(p, into: &uses)
            }
            if var p = s.playlist {
                p.items = p.items.map { i in
                    var i = i
                    switch i.content {
                    case .presentation(let path, let a): i.content = .presentation(path: songs[URL(fileURLWithPath: path).standardizedFileURL] ?? (path as NSString).lastPathComponent, arrangement: a)
                    case .media(let path): i.content = .media(path: addMedia(URL(fileURLWithPath: path)) ?? (path as NSString).lastPathComponent)
                    default: break
                    }
                    return i
                }
                m.playlists = [p]
            }
            // Macros the slides call, and whatever those macros use.
            var wanted = Array(uses.keys), taken: Set<String> = []
            while let id = wanted.popLast() {
                guard taken.insert(id).inserted, var x = s.macros.first(where: { $0.id.uppercased() == id }) else { continue }
                x.commands = x.commands.map { c in
                    switch c {
                    case .macro(let id, _): wanted.append(id.uppercased())
                    case .timer(let id, _): add(s.timers, id, &m.timers)
                    case .message(let id, _), .hideMessage(let id): add(s.messages, id, &m.messages)
                    case .prop(let id, _): add(s.props, id, &m.props)
                    case .clearGroup(let id): add(s.clearGroups, id, &m.clearGroups)
                    case .media(var i): i.path = addMedia(URL(fileURLWithPath: i.path)) ?? i.path; return .media(i)
                    case .audio(var i): i.path = addMedia(URL(fileURLWithPath: i.path)) ?? i.path; return .audio(i)
                    default: break
                    }
                    return c
                }
                m.macros.append(x)
            }
            for p in m.props { if let w = try? WireMessage(data: p.slide) { for r in MediaLink.references(in: w) { _ = addMedia(r.url) } } }
            for t in s.themes {
                let folder = s.themesFolder.appendingPathComponent(t)
                guard let e = FileManager.default.enumerator(atPath: folder.path) else { continue }
                for case let f as String in e where !(f as NSString).lastPathComponent.hasPrefix(".") {
                    let u = folder.appendingPathComponent(f)
                    if (try? u.resourceValues(forKeys: [.isRegularFileKey]))?.isRegularFile == true { try zip.add(file: u, as: "Themes/\(t)/\(f)") }
                }
                m.themes.append(t)
            }
            for (i, q) in queue.enumerated() { try Task.checkCancellation(); progress(Progress("Packing media", i, queue.count)); try zip.add(file: q.0, as: q.1) }
            guard !m.presentations.isEmpty || !queue.isEmpty else { throw ImportError.empty(s.name) }
            let e = JSONEncoder(); e.outputFormatting = [.sortedKeys, .prettyPrinted]; e.dateEncodingStrategy = .iso8601
            try zip.add(e.encode(m), as: "manifest.json")
            progress(Progress("Finishing")); try zip.finish()
            report.add(.done, [plural(m.presentations.count, "presentation"), plural(queue.count, "media file"), m.macros.isEmpty ? "" : plural(m.macros.count, "macro"), m.themes.isEmpty ? "" : plural(m.themes.count, "theme")].filter { !$0.isEmpty }.joined(separator: ", "))
            if !missing.isEmpty { report.add(.note, "\(plural(missing.count, "media file")) not found on this Mac and left out", missing.sorted().joined(separator: ", ")) }
            report.location = url
        } catch { zip.cancel(); throw error }
        return report
    }
    private static func add<T: Identifiable>(_ all: [T], _ id: UUID, _ to: inout [T]) where T.ID == UUID { if !to.contains(where: { $0.id == id }), let x = all.first(where: { $0.id == id }) { to.append(x) } }

    // MARK: Reading
    /// What a bundle holds, for the preview. Reading it changes nothing.
    public struct Contents: Sendable {
        public var name: String, songs: [(entry: String, title: String, library: String)], media: Int, bytes: Int64, playlists: [String], themes: [String], macros: Int
        var manifest: BundleManifest?
    }
    public static func contents(_ url: URL) throws -> Contents {
        let zip = try ZipReader(url: url)
        let isOurs = zip.entry("manifest.json") != nil
        var c = Contents(name: url.deletingPathExtension().lastPathComponent, songs: [], media: 0, bytes: zip.entries.reduce(0) { $0 + $1.size }, playlists: [], themes: [], macros: 0)
        if isOurs {
            try zip.checkPaths()
            let d = JSONDecoder(); d.dateDecodingStrategy = .iso8601
            guard let m = try? d.decode(BundleManifest.self, from: zip.data("manifest.json")), m.format == BundleManifest.format else { throw ArchiveError.notAnArchive }
            guard m.version <= BundleManifest.current else { throw ArchiveError.unsupported("This bundle was made by a newer version of Amvon. It") }
            for p in m.presentations.map(\.path) + m.media.map(\.path) where zip.entry(p) == nil { throw ArchiveError.missing(p) }
            for t in m.themes where ZipReader.safePath(t) != t { throw ArchiveError.unsafePath(t) }
            c.name = m.name; c.manifest = m; c.playlists = m.playlists.map(\.name); c.themes = m.themes; c.macros = m.macros.count; c.media = Set(m.media.map(\.path)).count
            c.songs = m.presentations.map { ($0.path, title($0.path), $0.library) }
        } else {
            // Made elsewhere: only file names are used, never the paths stored in the archive.
            c.songs = zip.entries.filter { !$0.isLink && $0.name.lowercased().hasSuffix(".pro") && !junk($0.name) }.map { ($0.name, title($0.name), c.name) }
            c.media = zip.entries.filter { !$0.isLink && !$0.isDirectory && !junk($0.name) && MediaLink.Kind(extension: ($0.name as NSString).pathExtension) != .other }.count
            if let d = try? zip.data("data") { c.playlists = ((try? ProPresenterConfig.playlists(d))?.items ?? []).map(\.name) }
        }
        guard !c.songs.isEmpty || c.media > 0 else { throw ImportError.empty(url.lastPathComponent) }
        return c
    }
    private static func file(_ n: String) -> String { FileName.safe((n.replacingOccurrences(of: "\\", with: "/") as NSString).lastPathComponent) }
    private static func title(_ n: String) -> String { (file(n) as NSString).deletingPathExtension }
    private static func junk(_ n: String) -> Bool { n.hasPrefix("__MACOSX") || (n as NSString).lastPathComponent.hasPrefix("._") }

    /// `library` puts everything into one library; nil keeps the libraries of the bundle.
    @MainActor public static func read(_ url: URL, library: String?, policy: ConflictPolicy, context: AppContext, progress: @escaping @MainActor (Progress) -> Void = { _ in }) async throws -> Report {
        let ws = context.workspace, c = try contents(url), zip = try ZipReader(url: url), m = c.manifest
        var report = Report("Import “\(c.name)”")
        let temp = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-bundle-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: temp) }
        try FileManager.default.createDirectory(at: temp, withIntermediateDirectories: true)
        context.documents.saveAll()

        // Media first, so presentations can point at it. A file already here with the same content is used again.
        var byOriginal: [String: URL] = [:], byName: [String: URL] = [:], byPath: [String: URL] = [:], reused = 0
        let files: [String] = m.map { Array(Set($0.media.map(\.path))).sorted() } ?? zip.entries.filter { !$0.isLink && !$0.isDirectory && !junk($0.name) && MediaLink.Kind(extension: ($0.name as NSString).pathExtension) != .other }.map(\.name)
        let needed = files.compactMap { zip.entry($0)?.size }.reduce(0, +)
        if let free = try? ws.root.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey]).volumeAvailableCapacityForImportantUsage, free > 0, needed > free - (500 << 20) { throw CocoaError(.fileWriteOutOfSpace) }
        for (i, path) in files.enumerated() {
            try Task.checkCancellation(); progress(Progress("Unpacking media", i, files.count))
            guard let e = zip.entry(path) else { continue }
            let name = file(path), folder = ws.mediaURL, backups = ws.backupsURL
            do {
                let o = try await Task.detached(priority: .userInitiated) { () -> SafeCopy.Outcome in
                    let t = temp.appendingPathComponent("\(i)-\(name)"); defer { try? FileManager.default.removeItem(at: t) }
                    try zip.extract(e, to: t)
                    return try SafeCopy.copy(t, to: folder, name: name, policy: .keepBoth, backups: backups)
                }.value
                switch o { case .identical(let u): reused += 1; byPath[path] = u; case .copied(let u), .replaced(let u), .kept(let u): byPath[path] = u }
                byName[MediaSearch.key(name)] = byPath[path]
            } catch let e as ArchiveError { report.add(.failed, name, e.localizedDescription) }
        }
        for x in m?.media ?? [] { byOriginal[x.original] = byPath[x.path] }
        let sizes = Dictionary((m?.media ?? []).map { ($0.original, $0.bytes) }, uniquingKeysWith: { a, _ in a })
        /// On the Mac the bundle came from, the original files are still there and stay in use.
        func target(_ u: URL) -> URL? {
            if let n = (try? u.resourceValues(forKeys: [.fileSizeKey]))?.fileSize, sizes[u.absoluteString].map({ $0 == Int64(n) }) ?? true { return nil }
            return byOriginal[u.absoluteString] ?? (m == nil ? byName[MediaSearch.key(u.lastPathComponent)] : nil)
        }
        if !files.isEmpty { report.add(.done, "Media files: " + tally([(byPath.count - reused, "copied"), (reused, "already here")])) }

        for t in c.themes { importTheme(t, zip, ws, policy, &report) }

        var songs: [String: URL] = [:], copied = 0, replaced = 0, same = 0, kept: [String] = []
        for (i, s) in c.songs.enumerated() {
            try Task.checkCancellation(); progress(Progress("Copying presentations", i, c.songs.count))
            do {
                let data = try zip.data(s.entry)
                let t = temp.appendingPathComponent("\(UUID().uuidString)/\(file(s.entry))")
                try FileManager.default.createDirectory(at: t.deletingLastPathComponent(), withIntermediateDirectories: true)
                try data.write(to: t)
                guard let p = try? ProPresentation(data: data) else { throw ArchiveError.damaged(s.title) }
                if MediaLink.references(in: p).contains(where: { target($0.url) != nil }) {
                    let d = try PresentationDocument(url: t, backups: temp.appendingPathComponent("Backups"))
                    d.edit("Relink media") { MediaLink.replace(in: &$0, target) }
                    try d.save()
                }
                let folder = ws.librariesURL.appendingPathComponent(FileName.safe(library ?? s.library))
                switch try SafeCopy.copy(t, to: folder, policy: policy, backups: ws.backupsURL) {
                case .copied(let u): copied += 1; songs[s.entry] = u
                case .identical(let u): same += 1; songs[s.entry] = u
                case .kept(let u): kept.append(s.title); songs[s.entry] = u
                case .replaced(let u): replaced += 1; songs[s.entry] = u; try? context.documents.opened(u)?.reloadFromDisk()
                }
            } catch { report.add(.failed, s.title, error.localizedDescription) }
        }
        ws.reloadLibraries()
        report.add(.done, "Presentations: " + tally([(copied, "copied"), (replaced, "replaced"), (same, "already here")]))
        if !kept.isEmpty { report.add(.skipped, plural(kept.count, "presentation") + " that differ in Amvon", kept.joined(separator: ", ")) }

        if let m {
            func adopt<T: Codable & Equatable & Identifiable>(_ items: [T], _ store: Store<T>, _ word: String, _ fix: (T) -> T = { $0 }) {
                let new = items.filter { x in !store.items.contains { "\($0.id)".caseInsensitiveCompare("\(x.id)") == .orderedSame } }.map(fix)
                guard !items.isEmpty else { return }
                store.items += new; store.save()
                report.add(.done, "\(word): " + tally([(new.count, "added"), (items.count - new.count, "already here")]))
            }
            func local(_ i: MediaItem) -> MediaItem { var i = i; i.path = byPath[i.path]?.path ?? i.path; return i }
            adopt(m.timers, ws.timers, "Timers"); adopt(m.messages, ws.messages, "Messages"); adopt(m.clearGroups, ws.clearGroups, "Clear groups")
            adopt(m.props, ws.props, "Props") { p in
                guard var w = try? WireMessage(data: p.slide) else { return p }
                var p = p; if MediaLink.replace(in: &w, target) > 0 { p.slide = w.encoded() }; return p
            }
            adopt(m.macros, ws.macros, "Macros") { x in var x = x; x.commands = x.commands.map { c in switch c { case .media(let i): .media(local(i)); case .audio(let i): .audio(local(i)); default: c } }; return x }
            for p in m.playlists {
                var p = p
                p.items = p.items.map { i in
                    var i = i
                    switch i.content {
                    case .presentation(let path, let a): i.content = .presentation(path: (songs[path] ?? ws.librariesURL.appendingPathComponent("Default/\(file(path))")).path, arrangement: a)
                    case .media(let path): i.content = .media(path: byPath[path]?.path ?? path)
                    default: break
                    }
                    return i
                }
                addPlaylist(p, ws, policy, &report)
            }
        } else if let d = try? zip.data("data"), let lists = try? ProPresenterConfig.playlists(d) {
            for t in lists.items {
                var p = Playlist(name: t.name); p.id = t.id
                p.items = t.items.map { e in
                    var i = e.item
                    if case .presentation(let path, let a) = i.content, let u = songs.first(where: { MediaSearch.key(file($0.key)) == MediaSearch.key(file(path)) })?.value { i.content = .presentation(path: u.path, arrangement: a) }
                    if case .media(let path) = i.content, let u = byName[MediaSearch.key(file(path))] { i.content = .media(path: u.path) }
                    return i
                }
                addPlaylist(p, ws, policy, &report)
            }
        }
        return report
    }
    @MainActor private static func addPlaylist(_ p: Playlist, _ ws: Workspace, _ policy: ConflictPolicy, _ report: inout Report) {
        if let i = ws.playlists.items.firstIndex(where: { $0.id == p.id }) {
            if ws.playlists.items[i] == p { report.add(.done, "Playlist “\(p.name)” is already here"); return }
            switch policy {
            case .skip: report.add(.skipped, "Playlist “\(p.name)” differs in Amvon"); return
            case .replace: ws.playlists.items[i] = p; report.add(.done, "Playlist “\(p.name)” replaced")
            case .keepBoth: var c = p, n = 2; c.id = UUID(); while ws.playlists.items.contains(where: { $0.name == "\(p.name) \(n)" }) { n += 1 }; c.name = "\(p.name) \(n)"; ws.playlists.items.append(c); report.add(.done, "Playlist “\(c.name)” added")
            }
        } else { ws.playlists.items.append(p); report.add(.done, "Playlist “\(p.name)” added") }
        ws.playlists.save()
    }
    @MainActor private static func importTheme(_ name: String, _ zip: ZipReader, _ ws: Workspace, _ policy: ConflictPolicy, _ report: inout Report) {
        let prefix = "Themes/\(name)/", entries = zip.entries.filter { $0.name.hasPrefix(prefix) && !$0.isDirectory }
        let folder = ws.themesURL.appendingPathComponent(name)
        do {
            guard let main = entries.first(where: { $0.name == prefix + "Theme" }) else { throw ArchiveError.missing(name) }
            let data = try zip.data(main); _ = try ProTheme(data: data)
            if let now = try? Data(contentsOf: folder.appendingPathComponent("Theme")) {
                if now == data { report.add(.done, "Theme “\(name)” is already here"); return }
                guard policy == .replace else { report.add(.skipped, "Theme “\(name)” differs in Amvon"); return }
                let old = ws.backupsURL.appendingPathComponent("Themes"); try FileManager.default.createDirectory(at: old, withIntermediateDirectories: true)
                try FileManager.default.moveItem(at: folder, to: FileName.free(old, "\(folder.lastPathComponent) \(SafeCopy.stamp())", ""))
            }
            for e in entries { try zip.extract(e, to: folder.appendingPathComponent(String(e.name.dropFirst(prefix.count)))) }
            report.add(.done, "Theme “\(name)” added")
        } catch { report.add(.failed, "Theme “\(name)”", error.localizedDescription) }
    }
}
