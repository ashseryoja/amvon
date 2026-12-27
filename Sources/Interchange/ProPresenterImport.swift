import Foundation
import Core
import ProFormat

/// A ProPresenter workspace on disk. Nothing here writes to it.
public struct ProPresenterSource: Hashable, Sendable, Identifiable {
    public let root: URL
    public var id: URL { root }
    public var name: String { root.lastPathComponent }
    public init(root: URL) { self.root = root.standardizedFileURL }

    public static func looksLikeWorkspace(_ u: URL) -> Bool { ["Libraries", "Configuration"].allSatisfy { FileManager.default.fileExists(atPath: u.appendingPathComponent($0).path) } }
    /// Workspaces in the usual places, current versions first.
    public static func discover(home: URL = FileManager.default.homeDirectoryForCurrentUser) -> [ProPresenterSource] {
        let spaces = home.appendingPathComponent("Library/Application Support/RenewedVision/ProPresenter/UserWorkspaces")
        let list = ((try? FileManager.default.contentsOfDirectory(at: spaces, includingPropertiesForKeys: nil, options: .skipsHiddenFiles)) ?? []).sorted { $0.path < $1.path }
        return (list + [home.appendingPathComponent("Documents/ProPresenter")]).filter(looksLikeWorkspace).map(ProPresenterSource.init(root:))
    }
    public func file(_ path: String) -> URL { root.appendingPathComponent(path) }
    func settings(_ path: String) -> Data? { (try? Data(contentsOf: file(path))).flatMap { $0.isEmpty ? nil : $0 } }

    public struct LibraryInfo: Hashable, Sendable, Identifiable { public var name: String, presentations: [URL], others: [String]; public var id: String { name } }
    public struct Inventory: Sendable {
        public var libraries: [LibraryInfo] = [], themes: [String] = [], counts: [ProPresenterCategory: Int] = [:]
        /// Macros that slides call although their definitions are gone: identifier, most common name, number of calls.
        public var missingMacros: [(id: String, name: String, uses: Int)] = []
        public var mediaFiles: [URL] = [], mediaBytes: Int64 = 0, missingMedia = 0, damaged: [String] = [], problems: [String] = []
        public var presentationCount: Int { libraries.reduce(0) { $0 + $1.presentations.count } }
    }
    public func themeFolders() -> [String] {
        guard let e = FileManager.default.enumerator(atPath: file("Themes").path) else { return [] }
        return e.compactMap { ($0 as? String).flatMap { $0.hasSuffix("/Theme") ? String($0.dropLast(6)) : nil } }.sorted { $0.localizedStandardCompare($1) == .orderedAscending }
    }
    /// Looks through everything, including which media and macros the slides use.
    public func inventory(progress: (Progress) -> Void = { _ in }) -> Inventory {
        var out = Inventory()
        let fm = FileManager.default
        for u in ((try? fm.contentsOfDirectory(at: file("Libraries"), includingPropertiesForKeys: [.isDirectoryKey], options: .skipsHiddenFiles)) ?? []) where (try? u.resourceValues(forKeys: [.isDirectoryKey]))?.isDirectory == true {
            let all = ((try? fm.contentsOfDirectory(at: u, includingPropertiesForKeys: nil, options: .skipsHiddenFiles)) ?? []).sorted { $0.lastPathComponent.localizedStandardCompare($1.lastPathComponent) == .orderedAscending }
            out.libraries.append(LibraryInfo(name: u.lastPathComponent, presentations: all.filter { $0.pathExtension.lowercased() == "pro" }, others: all.filter { $0.pathExtension.lowercased() != "pro" }.map(\.lastPathComponent)))
        }
        out.libraries.sort { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        out.themes = themeFolders()
        func count<T>(_ c: ProPresenterCategory, _ path: String, _ read: (Data) throws -> [T]) -> [T] {
            guard let d = settings(path) else { out.counts[c, default: 0] += 0; return [] }
            do { let r = try read(d); out.counts[c, default: 0] += r.count; return r } catch { out.problems.append("The file \(path) could not be read."); return [] }
        }
        _ = count(.playlists, "Playlists/Library") { try ProPresenterConfig.playlists($0).items }
        var media: [URL] = []
        for (f, audio) in [("Playlists/Media", false), ("Playlists/Audio", true)] { media += count(.mediaPlaylists, f) { try ProPresenterConfig.mediaPlaylists($0, audio: audio).items }.flatMap(\.items).map { URL(fileURLWithPath: $0.path) } }
        let macros = count(.macros, "Configuration/Macros") { try ProPresenterConfig.macros($0, media: { ProPresenterConfig.mediaItem(ProAction.media($0), name: nil) }).items }
        _ = count(.props, "Configuration/Props") { d in media += try MediaLink.references(in: d).map(\.url); return try ProPresenterConfig.props(d).items }
        _ = count(.messages, "Configuration/Messages") { try ProPresenterConfig.messages($0, themeName: { _ in nil }).items }
        _ = count(.timers, "Configuration/Timers") { try ProPresenterConfig.timers($0).items }
        _ = count(.groups, "Configuration/Groups") { try ProPresenterConfig.groups($0).items }
        _ = count(.labels, "Configuration/Labels") { try ProPresenterConfig.labels($0).items }
        _ = count(.clearGroups, "Configuration/ClearGroups") { try ProPresenterConfig.clearGroups($0).items }
        _ = count(.stageLayouts, "Configuration/Stage") { try ProPresenterConfig.stageLayouts($0).items }
        if let d = settings("Configuration/Workspace") {
            if let w = try? WireMessage(data: d) { let s = ProPresenterConfig.screens(w) { _, _ in nil }; out.counts[.screens] = s.screens.count; out.counts[.looks] = s.looks.count + w.messages(4).count } else { out.problems.append("The file Configuration/Workspace could not be read.") }
        }
        // Slides are read last, because there are many.
        var uses: [String: [String: Int]] = [:], done = 0
        let total = out.presentationCount
        for u in out.libraries.flatMap(\.presentations) {
            autoreleasepool {
                if let d = try? Data(contentsOf: u), let p = try? ProPresentation(data: d) {
                    ProPresenterConfig.macroUses(p, into: &uses)
                    if d.range(of: Data("file:".utf8)) != nil { media += MediaLink.references(in: p).map(\.url) }
                } else { out.damaged.append(u.lastPathComponent) }
            }
            done += 1; if done % 10 == 0 { progress(Progress("Reading presentations", done, total)) }
        }
        let known = Set(macros.map { $0.id.uppercased() })
        out.missingMacros = uses.filter { !known.contains($0.key) }.map { id, names in (id, names.max { ($0.value, $1.key) < ($1.value, $0.key) }!.key, names.values.reduce(0, +)) }.sorted { $0.uses > $1.uses }
        for u in Set(media.map(\.standardizedFileURL)).sorted(by: { $0.path < $1.path }) where u.isFileURL && MediaLink.Kind(extension: u.pathExtension) != .other {
            if let v = try? u.resourceValues(forKeys: [.fileSizeKey, .isRegularFileKey]), v.isRegularFile == true { out.mediaFiles.append(u); out.mediaBytes += Int64(v.fileSize ?? 0) } else { out.missingMedia += 1 }
        }
        return out
    }
}
extension ProAction { static func media(_ m: ProMedia) -> ProAction { var a = ProAction(kind: .media); a.media = m; return a } }

public enum ProPresenterCategory: String, Codable, CaseIterable, Sendable, Identifiable {
    case libraries, themes, playlists, mediaPlaylists, macros, props, messages, timers, groups, labels, clearGroups, screens, looks, stageLayouts
    public var id: String { rawValue }
    public var title: String {
        switch self {
        case .libraries: "Libraries"; case .themes: "Themes"; case .playlists: "Playlists"; case .mediaPlaylists: "Media and audio playlists"; case .macros: "Macros"; case .props: "Props"; case .messages: "Messages"
        case .timers: "Timers"; case .groups: "Group names and colours"; case .labels: "Slide labels"; case .clearGroups: "Clear groups"; case .screens: "Screens"; case .looks: "Looks and masks"; case .stageLayouts: "Stage layouts"
        }
    }
    public var symbol: String {
        switch self {
        case .libraries: "books.vertical"; case .themes: "paintpalette"; case .playlists: "list.bullet.rectangle"; case .mediaPlaylists: "photo.stack"; case .macros: "square.stack.3d.up"; case .props: "seal"; case .messages: "text.bubble"
        case .timers: "timer"; case .groups: "tag"; case .labels: "bookmark"; case .clearGroups: "xmark.circle"; case .screens: "display.2"; case .looks: "eye"; case .stageLayouts: "person.wave.2"
        }
    }
}

public struct ProPresenterOptions: Sendable {
    public var categories = Set(ProPresenterCategory.allCases)
    /// Nil means all of them.
    public var libraries: Set<String>?, themes: Set<String>?
    public var policy = ConflictPolicy.skip, copiesMedia = false, createsMissingMacros = true, usesLiveLook = true
    public init() {}
}

/// Copies a ProPresenter workspace into ours. The source is only ever read.
@MainActor public final class ProPresenterImporter {
    private let source: ProPresenterSource, options: ProPresenterOptions, ws: Workspace, documents: DocumentStore?
    private let progress: (Progress) -> Void
    private var report = Report("Import from ProPresenter")
    /// Presentation path in ProPresenter, from “Libraries” down → our file. The same for media and themes that were renamed.
    private var files: [String: URL] = [:], media: [String: String] = [:], themeNames: [String: String] = [:]
    public private(set) var liveLook: UUID?

    public init(_ source: ProPresenterSource, options: ProPresenterOptions, workspace: Workspace, documents: DocumentStore? = nil, progress: @escaping (Progress) -> Void = { _ in }) {
        self.source = source; self.options = options; ws = workspace; self.documents = documents; self.progress = progress
    }
    private func wants(_ c: ProPresenterCategory) -> Bool { options.categories.contains(c) }

    public func run(_ inventory: ProPresenterSource.Inventory) async -> Report {
        let a = source.root.resolvingSymlinksInPath().path + "/", b = ws.root.resolvingSymlinksInPath().path + "/"
        guard !b.hasPrefix(a), !a.hasPrefix(b) else { report.add(.failed, "The Amvon workspace and the ProPresenter folder are inside each other", "Nothing was copied."); return report }
        documents?.saveAll()
        if options.copiesMedia { await copyMedia(inventory.mediaFiles) }
        if wants(.themes) { await copyThemes((options.themes.map { t in inventory.themes.filter(t.contains) } ?? inventory.themes)) }
        if wants(.libraries) { await copyLibraries(inventory.libraries.filter { options.libraries?.contains($0.name) ?? true }) }
        if Task.isCancelled { return cancelled() }
        progress(Progress("Converting settings"))
        if wants(.groups) { named(\.groupColors, "Configuration/Groups", .groups, ProPresenterConfig.groups) }
        if wants(.labels) { named(\.slideLabels, "Configuration/Labels", .labels, ProPresenterConfig.labels) }
        if wants(.timers) { convert("Configuration/Timers", .timers, ws.timers, name: \.name, setID: { $0.id = UUID() }, ProPresenterConfig.timers) }
        if wants(.clearGroups) {
            convert("Configuration/ClearGroups", .clearGroups, ws.clearGroups, name: \.name, setID: { $0.id = UUID() }, ProPresenterConfig.clearGroups)
            // The “All” group of a new workspace steps aside when an imported one does the same.
            let all = Set(OutputLayer.allCases).subtracting([.mask]), same = ws.clearGroups.items.filter { $0.layers == all }
            if same.count > 1, let i = ws.clearGroups.items.firstIndex(where: { $0.name == "All" && $0.layers == all && $0.symbol == ClearGroupSpec(name: "", layers: []).symbol }) { ws.clearGroups.items.remove(at: i); ws.clearGroups.save() }
        }
        if wants(.props) { convert("Configuration/Props", .props, ws.props, name: \.name, setID: { $0.id = UUID() }) { d in var r = try ProPresenterConfig.props(d); if options.copiesMedia { r.items = r.items.map(relinked) }; return r } }
        if wants(.messages) { convert("Configuration/Messages", .messages, ws.messages, name: \.name, setID: { $0.id = UUID() }) { d in try ProPresenterConfig.messages(d) { [self] id in themeSlide(id) } } }
        if wants(.stageLayouts) { convert("Configuration/Stage", .stageLayouts, ws.stageLayouts, name: \.name, setID: { $0.id = UUID() }, ProPresenterConfig.stageLayouts) }
        if wants(.macros) { importMacros(inventory) }
        if wants(.screens) || wants(.looks) { await importScreens() }
        if wants(.playlists) { importPlaylists() }
        if wants(.mediaPlaylists) { for (f, audio) in [("Playlists/Media", false), ("Playlists/Audio", true)] { convert(f, .mediaPlaylists, ws.media, name: \.name, setID: { $0.id = UUID() }) { d in
            var r = try ProPresenterConfig.mediaPlaylists(d, audio: audio)
            var gone = 0
            for i in r.items.indices { for j in r.items[i].items.indices { let p = r.items[i].items[j].path; r.items[i].items[j].path = media[p] ?? p; if !FileManager.default.fileExists(atPath: r.items[i].items[j].path) { gone += 1 } } }
            if gone > 0 { r.notes.append("\(plural(gone, "file")) of the \(audio ? "audio" : "media") playlists \(gone == 1 ? "is" : "are") not on this Mac. Missing media can look for them.") }
            return r
        } } }
        leftOut()
        return report
    }
    private func cancelled() -> Report { report.cancelled = true; report.add(.note, "Stopped by you", "What had been copied by then stays."); return report }

    // MARK: Files
    private func copyMedia(_ files: [URL]) async {
        let folder = ws.mediaURL, backups = ws.backupsURL
        var copied = 0, same = 0, failed = 0
        for (i, u) in files.enumerated() {
            if Task.isCancelled { return }
            progress(Progress("Copying media", i, files.count))
            // Files that share a name but not their content are always both kept, whatever is chosen for presentations.
            switch await Task.detached(priority: .userInitiated, operation: { Result { try SafeCopy.copy(u, to: folder, policy: .keepBoth, backups: backups) } }).value {
            case .success(let o):
                switch o { case .identical(let t): same += 1; media[u.path] = t.path; case .copied(let t), .replaced(let t), .kept(let t): copied += 1; media[u.path] = t.path }
            case .failure(let e): failed += 1; report.add(.failed, u.lastPathComponent, e.localizedDescription)
            }
        }
        report.add(.done, "Media files: " + tally([(copied, "copied"), (same, "already here")]), failed > 0 ? "\(plural(failed, "file")) could not be copied." : "")
    }
    private func copyThemes(_ names: [String]) async {
        let fm = FileManager.default
        var copied = 0, same = 0, kept: [String] = []
        for (i, name) in names.enumerated() {
            if Task.isCancelled { return }
            progress(Progress("Copying themes", i, names.count))
            let from = source.file("Themes").appendingPathComponent(name), base = ws.themesURL.appendingPathComponent(name)
            do {
                let data = try Data(contentsOf: from.appendingPathComponent("Theme"))
                _ = try ProTheme(data: data)
                var to = base, exists = fm.fileExists(atPath: to.path), n = 2
                func final(_ folder: URL) throws -> Data { try Self.localised(data, assets: from.appendingPathComponent("Assets"), target: folder.appendingPathComponent("Assets")) }
                func isSame(_ folder: URL) throws -> Bool { let now = try? Data(contentsOf: folder.appendingPathComponent("Theme")); return try now == data || now == final(folder) }
                if exists, try isSame(to) { same += 1; themeNames[name] = name; continue }
                if exists, options.policy == .skip { kept.append(name); themeNames[name] = name; continue }
                if exists, options.policy == .keepBoth {
                    var found = false
                    repeat { to = ws.themesURL.appendingPathComponent("\(name) \(n)"); n += 1; exists = fm.fileExists(atPath: to.path); if exists, try isSame(to) { found = true; break } } while exists
                    themeNames[name] = "\(name) \(n - 1)"
                    if found { same += 1; continue }
                }
                // Built aside, then moved into place in one step.
                let part = ws.themesURL.appendingPathComponent(".amvon-\(UUID().uuidString)")
                defer { try? fm.removeItem(at: part) }
                try fm.createDirectory(at: part, withIntermediateDirectories: true)
                if fm.fileExists(atPath: from.appendingPathComponent("Assets").path) { try fm.copyItem(at: from.appendingPathComponent("Assets"), to: part.appendingPathComponent("Assets")) }
                try final(to).write(to: part.appendingPathComponent("Theme"))
                try fm.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
                if exists { // replace: the old theme goes to Backups
                    let old = ws.backupsURL.appendingPathComponent("Themes"); try fm.createDirectory(at: old, withIntermediateDirectories: true)
                    try fm.moveItem(at: to, to: FileName.free(old, "\(to.lastPathComponent) \(SafeCopy.stamp())", ""))
                }
                try fm.moveItem(at: part, to: to)
                if themeNames[name] == nil { themeNames[name] = name }
                copied += 1
            } catch { report.add(.failed, "Theme “\(name)”", error.localizedDescription) }
        }
        report.add(.done, "Themes: " + tally([(copied, "copied"), (same, "already here")]))
        if !kept.isEmpty { report.add(.skipped, plural(kept.count, "theme") + " that differ in Amvon", kept.joined(separator: ", ")) }
    }
    /// Pictures that belong to a theme are looked for next to the copy, so it keeps working without ProPresenter.
    nonisolated static func localised(_ data: Data, assets: URL, target: URL) throws -> Data {
        var m = try WireMessage(data: data)
        let n = MediaLink.replace(in: &m) { u in FileManager.default.fileExists(atPath: assets.appendingPathComponent(u.lastPathComponent).path) ? target.appendingPathComponent(u.lastPathComponent) : nil }
        return n > 0 ? m.encoded() : data
    }
    private func copyLibraries(_ list: [ProPresenterSource.LibraryInfo]) async {
        let total = list.reduce(0) { $0 + $1.presentations.count }, backups = ws.backupsURL
        var done = 0
        for l in list {
            var copied = 0, same = 0, replaced = 0, kept: [String] = [], unreadable: [String] = []
            let folder = ws.librariesURL.appendingPathComponent(l.name)
            try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            for u in l.presentations {
                if Task.isCancelled { break }
                if done % 5 == 0 { progress(Progress("Copying “\(l.name)”", done, total)) }
                done += 1
                let policy = options.policy
                let r = await Task.detached(priority: .userInitiated) { () -> (Result<SafeCopy.Outcome, Error>, Bool) in
                    (Result { try SafeCopy.copy(u, to: folder, policy: policy, backups: backups) }, (try? ProPresentation(data: Data(contentsOf: u))) != nil)
                }.value
                if !r.1 { unreadable.append(u.lastPathComponent) }
                switch r.0 {
                case .success(let o):
                    let t: URL
                    switch o {
                    case .copied(let x): copied += 1; t = x
                    case .identical(let x): same += 1; t = x
                    case .kept(let x): kept.append(x.deletingPathExtension().lastPathComponent); t = x
                    case .replaced(let x): replaced += 1; t = x; try? documents?.document(x).reloadFromDisk()
                    }
                    files[Self.key("\(l.name)/\(u.lastPathComponent)")] = t
                case .failure(let e): report.add(.failed, u.lastPathComponent, e.localizedDescription)
                }
            }
            report.add(.done, "Library “\(l.name)”: " + tally([(copied, "copied"), (replaced, "replaced"), (same, "already here")]))
            if !kept.isEmpty { report.add(.skipped, "\(plural(kept.count, "presentation")) in “\(l.name)” that differ in Amvon", kept.joined(separator: ", ")) }
            if !unreadable.isEmpty { report.add(.note, "\(plural(unreadable.count, "presentation")) copied as they are, but damaged or of an unknown version", unreadable.joined(separator: ", ")) }
            if !l.others.isEmpty { report.add(.skipped, "\(plural(l.others.count, "file")) in “\(l.name)” that \(l.others.count == 1 ? "is not a presentation" : "are not presentations")", l.others.joined(separator: ", ")) }
        }
        ws.reloadLibraries()
    }
    static func key(_ s: String) -> String { s.precomposedStringWithCanonicalMapping.lowercased() }

    // MARK: Settings
    /// Adds converted things to a list by identifier, following the chosen policy.
    private func convert<T: Codable & Equatable & Identifiable>(_ path: String, _ category: ProPresenterCategory, _ store: Store<T>, name: WritableKeyPath<T, String>, setID: (inout T) -> Void, _ read: (Data) throws -> Converted<T>) {
        guard let d = source.settings(path) else { return }
        do {
            let r = try read(d)
            merge(r.items, into: store, category, name: name, setID: setID)
            notes(r.notes)
        } catch { report.add(.failed, category.title, "The file \(path) could not be read, so nothing was taken from it.") }
    }
    private func merge<T: Codable & Equatable & Identifiable>(_ items: [T], into store: Store<T>, _ category: ProPresenterCategory, name: WritableKeyPath<T, String>, setID: (inout T) -> Void, front: Bool = false) {
        var list = store.items, new: [T] = [], replaced = 0, same = 0, kept: [String] = []
        for x in items {
            guard let i = list.firstIndex(where: { "\($0.id)".caseInsensitiveCompare("\(x.id)") == .orderedSame }) else { new.append(x); continue }
            if list[i] == x { same += 1; continue }
            switch options.policy {
            case .skip: kept.append(x[keyPath: name])
            case .replace: list[i] = x; replaced += 1
            case .keepBoth:
                var c = x; setID(&c)
                let base = x[keyPath: name]; var n = 2
                // A copy made by an earlier run is recognised by everything except its name and identifier.
                func isTwin(_ y: T) -> Bool { var a = y, b = c; a[keyPath: name] = ""; b[keyPath: name] = ""; return y[keyPath: name].hasPrefix(base + " ") && Self.bare(a) == Self.bare(b) }
                if list.contains(where: isTwin) { same += 1; continue }
                while (list + new).contains(where: { $0[keyPath: name] == "\(base) \(n)" }) { n += 1 }
                c[keyPath: name] = "\(base) \(n)"; new.append(c)
            }
        }
        store.items = front ? new + list : list + new; store.save()
        guard !items.isEmpty else { return }
        if new.count + replaced + same > 0 { report.add(.done, "\(category.title): " + tally([(new.count, "added"), (replaced, "replaced"), (same, "already here")])) }
        if !kept.isEmpty { report.add(.skipped, "\(category.title): \(plural(kept.count, "item")) that differ in Amvon", kept.joined(separator: ", ")) }
    }
    private static func bare<T: Encodable>(_ x: T) -> NSDictionary? {
        guard let d = try? JSONEncoder().encode(x), let o = try? JSONSerialization.jsonObject(with: d) as? [String: Any] else { return nil }
        return o.filter { $0.key != "id" } as NSDictionary
    }
    /// Groups and labels have no identifier of their own in our model; the name decides.
    private func named(_ store: KeyPath<Workspace, Store<NamedColor>>, _ path: String, _ category: ProPresenterCategory, _ read: (Data) throws -> Converted<NamedColor>) {
        guard let d = source.settings(path) else { return }
        guard let r = try? read(d) else { report.add(.failed, category.title, "The file \(path) could not be read."); return }
        // A list nobody has changed yet has no file of its own; the user's own groups then take its place.
        let untouched = category == .groups && !r.items.isEmpty && !FileManager.default.fileExists(atPath: ws.root.appendingPathComponent("Settings/groups.json").path)
        var list = untouched ? [] : ws[keyPath: store].items, added = 0, replaced = 0, same = 0, kept: [String] = []
        for x in r.items {
            if let i = list.firstIndex(where: { $0.name.caseInsensitiveCompare(x.name) == .orderedSame }) {
                if list[i] == x { same += 1 } else if options.policy == .replace { list[i] = x; replaced += 1 } else { kept.append(x.name) } // two groups of one name would be useless
            } else { list.append(x); added += 1 }
        }
        ws[keyPath: store].items = list; ws[keyPath: store].save()
        if added + replaced + same > 0 { report.add(.done, "\(category.title): " + tally([(added, "added"), (replaced, "replaced"), (same, "already here")])) }
        if !kept.isEmpty { report.add(.skipped, "\(category.title): kept the Amvon version", kept.joined(separator: ", ")) }
    }
    private func notes(_ n: [String]) { var seen: Set<String> = []; for x in n where seen.insert(x).inserted { report.add(.note, x) } }

    private func importMacros(_ inventory: ProPresenterSource.Inventory) {
        convert("Configuration/Macros", .macros, ws.macros, name: \.name, setID: { $0.id = UUID().uuidString }) { d in
            try ProPresenterConfig.macros(d) { [self] m in ProPresenterConfig.mediaItem(.media(m), name: nil).map { var i = $0; i.path = media[i.path] ?? i.path; return i } }
        }
        let missing = inventory.missingMacros.filter { m in !ws.macros.items.contains { $0.id.caseInsensitiveCompare(m.id) == .orderedSame } }
        guard !missing.isEmpty else { return }
        let list = missing.map { "“\($0.name)” (\(plural($0.uses, "slide action")))" }.joined(separator: ", ")
        if options.createsMissingMacros {
            for m in missing { var s = MacroSpec(name: m.name.isEmpty ? "Unnamed macro" : m.name); s.id = m.id; s.collection = "From slides"; ws.macros.items.append(s) }
            ws.macros.save()
            report.add(.note, "\(plural(missing.count, "macro")) that slides call no longer \(missing.count == 1 ? "exists" : "exist") in ProPresenter", "Empty macros with the same identifiers were created, so the slides will run whatever you put into them: \(list).")
        } else { report.add(.note, "Slides call \(plural(missing.count, "macro")) that no longer \(missing.count == 1 ? "exists" : "exist") in ProPresenter", list) }
    }
    private func relinked(_ p: PropSpec) -> PropSpec {
        guard var m = try? WireMessage(data: p.slide) else { return p }
        var p = p
        if MediaLink.replace(in: &m, { [media] u in media[u.path].map { URL(fileURLWithPath: $0) } }) > 0 { p.slide = m.encoded() }
        return p
    }
    // MARK: Screens and Looks
    /// Finds which of our themes a stored path means, and the slide in it.
    private func theme(_ path: String, _ slide: String) -> ThemeReference? {
        let p = URL(string: path)?.path ?? path
        guard let r = p.range(of: "/Themes/", options: .backwards) else { return nil }
        let name = p[r.upperBound...].replacingOccurrences(of: "/Theme$", with: "", options: .regularExpression)
        let ours = themeNames[name] ?? name
        return ws.theme(ours)?.slides.first { $0.id.caseInsensitiveCompare(slide) == .orderedSame }.map { ThemeReference(theme: ours, slideID: $0.id) }
    }
    private func themeSlide(_ id: String) -> ThemeReference? {
        guard !id.isEmpty else { return nil }
        for n in ws.themeNames() { if let s = ws.theme(n)?.slides.first(where: { $0.id.caseInsensitiveCompare(id) == .orderedSame }) { return ThemeReference(theme: n, slideID: s.id) } }
        return nil
    }
    private func importScreens() async {
        guard let d = source.settings("Configuration/Workspace") else { return }
        guard let w = try? WireMessage(data: d) else { report.add(.failed, "Screens and Looks", "The file Configuration/Workspace could not be read."); return }
        if wants(.looks) { // a Look is useless without its theme, so that theme comes along even if themes were not chosen
            let needed = Set((w.messages(2) + w.messages(3)).flatMap { $0.messages(3) }.compactMap { $0.message(5)?.string(1) }.compactMap { p -> String? in
                let p = URL(string: p)?.path ?? p
                return p.range(of: "/Themes/", options: .backwards).map { p[$0.upperBound...].replacingOccurrences(of: "/Theme$", with: "", options: .regularExpression) }
            }).filter { themeNames[$0] == nil && FileManager.default.fileExists(atPath: source.file("Themes/\($0)/Theme").path) }
            if !needed.isEmpty { await copyThemes(needed.sorted()) }
        }
        let r = ProPresenterConfig.screens(w, theme: theme)
        if wants(.screens) {
            // The two screens a new workspace starts with make room if nobody has set them up.
            let untouched = ws.screens.items.filter { s in !r.screens.contains { $0.id == s.id } && ["Main", "Stage"].contains(s.name) && s.outputs == [OutputTarget()] && s.stageLayout == nil && !ws.looks.items.contains { $0.screens[s.id] != nil } }
            merge(r.screens, into: ws.screens, .screens, name: \.name, setID: { $0.id = UUID() }, front: true)
            let hasAudience = r.screens.contains { !$0.isStage }, hasStage = r.screens.contains(where: \.isStage)
            let spare = untouched.filter { $0.isStage ? hasStage : hasAudience }.map(\.id)
            if !spare.isEmpty { ws.screens.items.removeAll { spare.contains($0.id) }; ws.screens.save() }
            report.add(.note, "Outputs stay off", "Check which display each screen uses before turning Audience or Stage on.")
        }
        if wants(.looks) {
            merge(ProPresenterConfig.masks(w).items, into: ws.masks, .looks, name: \.name, setID: { $0.id = UUID() })
            let blank = ws.looks.items.filter { l in l.name == "Default" && l.screens.isEmpty && !r.looks.contains { $0.id == l.id } }.map(\.id)
            merge(r.looks, into: ws.looks, .looks, name: \.name, setID: { $0.id = UUID() }, front: true)
            if !r.looks.isEmpty, !blank.isEmpty { ws.looks.items.removeAll { blank.contains($0.id) }; ws.looks.save() }
            if options.usesLiveLook, let live = r.liveLook, let i = ws.looks.items.firstIndex(where: { $0.id == live }) {
                ws.looks.items.insert(ws.looks.items.remove(at: i), at: 0); ws.looks.save(); liveLook = live
                for (screen, s) in ws.looks.items[0].screens { if let t = s.theme { // say it plainly: this is what makes the songs look right
                    let name = ws.screens.items.first { $0.id == screen }?.name ?? "a screen", n = (ws.theme(t.theme)?.slides.firstIndex { $0.id == t.slideID } ?? 0) + 1
                    report.add(.done, "Look “\(ws.looks.items[0].name)” shows songs on “\(name)” in the theme “\(t.theme)”, slide \(n)")
                } }
            }
        }
        notes(r.notes)
    }
    private func importPlaylists() {
        guard let d = source.settings("Playlists/Library") else { return }
        guard let r = try? ProPresenterConfig.playlists(d) else { report.add(.failed, "Playlists", "The file Playlists/Library could not be read."); return }
        var missing: Set<String> = []
        let lists = r.items.map { t -> Playlist in
            var p = Playlist(name: t.name); p.id = t.id; p.folder = t.folder
            p.items = t.items.map { e in
                var i = e.item
                switch i.content {
                case .presentation(let path, let arrangement):
                    // The end of the path decides, so playlists from another Mac work too.
                    let parts = path.components(separatedBy: "/"), tail = parts.suffix(2).joined(separator: "/")
                    let target = files[Self.key(tail)] ?? ws.librariesURL.appendingPathComponent(tail)
                    if !FileManager.default.fileExists(atPath: target.path) { missing.insert(target.deletingPathExtension().lastPathComponent) }
                    i.content = .presentation(path: target.path, arrangement: arrangement)
                case .media(let path): i.content = .media(path: media[path] ?? path)
                default: break
                }
                return i
            }
            return p
        }
        merge(lists, into: ws.playlists, .playlists, name: \.name, setID: { $0.id = UUID() })
        if !missing.isEmpty { report.add(.note, "Playlists mention \(plural(missing.count, "presentation")) that \(missing.count == 1 ? "is" : "are") not in the copied libraries", missing.sorted().joined(separator: ", ")) }
        notes(r.notes)
    }
    /// Names what exists in the source and has no place here.
    private func leftOut() {
        func filled(_ f: String, empty: Int = 2) -> Bool { (try? source.file(f).resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? 0 > empty }
        if let d = source.settings("Configuration/KeyMappings"), let m = try? WireMessage(data: d), m.fields.contains(where: { $0.number > 1 }) { report.add(.skipped, "Changed keyboard shortcuts", "Set them again in Amvon.") }
        if filled("Configuration/CommunicationDevices") { report.add(.skipped, "Connected devices", "Their settings belong to ProPresenter; add the devices again in Amvon.") }
        if filled("Configuration/CCLI", empty: 0) { report.add(.skipped, "Copyright display settings", "Amvon does not have this feature. The licence details inside songs are kept.") }
        if filled("Playlists/PlaylistTemplates", empty: 0) { report.add(.skipped, "Playlist templates", "Their format could not be checked on a real file.") }
        if let d = source.settings("Configuration/Workspace"), let w = try? WireMessage(data: d) {
            if w.has(5) { report.add(.skipped, "Video inputs", "Cameras are chosen again in Amvon, because their identifiers differ.") }
            if w.has(7) || w.has(10) || w.has(11) { report.add(.skipped, "Audio device settings", "Choose the devices in the settings of Amvon.") }
        }
    }
}
