import AppKit
import CryptoKit
import Foundation
import zlib
import Core
import ProFormat

struct BackupManifest: Codable, Equatable, Sendable {
    enum Kind: String, Codable, Sendable { case automatic, manual, beforeRestore
        var title: String { switch self { case .automatic: "Automatic"; case .manual: "Made by hand"; case .beforeRestore: "Before a restore" } } }
    static let format = "amvon-backup", current = 1
    var format = Self.format, version = Self.current
    var created = Date()
    var kind: Kind, root: String, fingerprint: String, hasMedia: Bool, presentations: Int, themes: Int
}
/// One backup on disk.
public struct BackupFile: Identifiable, Equatable, Sendable {
    public let url: URL, bytes: Int64
    let manifest: BackupManifest
    public var id: URL { url }
    public var created: Date { manifest.created }
}

/// A whole workspace in one ZIP file.
public enum Backups {
    public static let fileExtension = "amvonbackup"
    struct Source: Sendable { var path: String, url: URL, bytes: Int64, changed: Date }
    static func folder(_ root: URL) -> URL { root.appendingPathComponent("Backups/Workspace") }

    static func sources(_ root: URL, media: Bool) -> [Source] {
        var out: [Source] = []
        for part in ["Libraries", "Themes", "Settings", "Bibles"] + (media ? ["Media"] : []) {
            guard let e = FileManager.default.enumerator(atPath: root.appendingPathComponent(part).path) else { continue }
            for case let p as String in e {
                let name = (p as NSString).lastPathComponent
                if name.hasPrefix(".") { continue }
                let u = root.appendingPathComponent(part).appendingPathComponent(p)
                guard let v = try? u.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey, .contentModificationDateKey]), v.isRegularFile == true, !name.contains(".unreadable-") else { continue }
                out.append(Source(path: "\(part)/\(p)", url: u, bytes: Int64(v.fileSize ?? 0), changed: v.contentModificationDate ?? .distantPast))
            }
        }
        return out.sorted { $0.path < $1.path }
    }
    /// Changes whenever a file is added, removed or edited. Settings are written again and again without a change, so their content counts instead of the date.
    static func fingerprint(_ s: [Source]) -> String {
        var h = SHA256()
        for x in s { h.update(data: Data("\(x.path)|\(x.bytes)|\(x.path.hasPrefix("Settings/") ? 0 : x.changed.timeIntervalSince1970)\n".utf8)); if x.path.hasPrefix("Settings/"), let d = try? Data(contentsOf: x.url) { h.update(data: canonical(d)) } }
        return h.finalize().map { String(format: "%02x", $0) }.joined()
    }
    static func make(_ root: URL, to folder: URL, kind: BackupManifest.Kind, media: Bool, isCancelled: () -> Bool = { false }, progress: (Progress) -> Void = { _ in }) throws -> BackupFile {
        let s = sources(root, media: media), need = s.reduce(0) { $0 + $1.bytes }
        guard !s.isEmpty else { throw ImportError.empty(root.lastPathComponent) }
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        if let free = try? folder.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey]).volumeAvailableCapacityForImportantUsage, free > 0, need > free - (500 << 20) { throw CocoaError(.fileWriteOutOfSpace) }
        let u = FileName.free(folder, "Amvon \(SafeCopy.stamp())", fileExtension), zip = try ZipWriter(u)
        do {
            for (i, x) in s.enumerated() {
                if isCancelled() || Task.isCancelled { throw CancellationError() }
                if i % 10 == 0 { progress(Progress("Backing up", i, s.count)) }
                // A song saved or deleted at this very moment must not stop the backup of all the others.
                do { try zip.add(file: x.url, as: x.path) } catch { if FileManager.default.fileExists(atPath: x.url.path) { throw error } }
            }
            let m = BackupManifest(kind: kind, root: root.standardizedFileURL.path, fingerprint: fingerprint(s), hasMedia: media, presentations: s.filter { $0.path.hasPrefix("Libraries/") && $0.path.lowercased().hasSuffix(".pro") }.count, themes: s.filter { $0.path.hasPrefix("Themes/") && $0.path.hasSuffix("/Theme") }.count)
            let e = JSONEncoder(); e.dateEncodingStrategy = .iso8601; e.outputFormatting = [.sortedKeys]
            try zip.add(e.encode(m), as: "backup.json"); try zip.finish()
            return try open(u) // also proves that it can be read
        } catch { zip.cancel(); throw error }
    }
    private static func size(_ u: URL) -> Int64 { Int64((try? FileManager.default.attributesOfItem(atPath: u.path))?[.size] as? Int ?? 0) }
    public static func open(_ u: URL) throws -> BackupFile {
        let zip = try ZipReader(url: u); try zip.checkPaths()
        let d = JSONDecoder(); d.dateDecodingStrategy = .iso8601
        guard zip.entry("backup.json") != nil, let m = try? d.decode(BackupManifest.self, from: zip.data("backup.json")), m.format == BackupManifest.format else { throw ImportError.unreadable(u.lastPathComponent) }
        guard m.version <= BackupManifest.current else { throw ArchiveError.unsupported(u.lastPathComponent) }
        return BackupFile(url: u, bytes: size(u), manifest: m)
    }
    /// Newest first. Files that are not our backups are left out.
    public static func list(_ folder: URL) -> [BackupFile] {
        ((try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []).filter { !$0.hasPrefix(".") && $0.hasSuffix("." + fileExtension) }.compactMap { try? open(folder.appendingPathComponent($0)) }.sorted { ($0.created, $0.url.path) > ($1.created, $1.url.path) }
    }
    /// Removes the oldest automatic backups of this workspace. Those made by hand stay until they are deleted by hand.
    static func prune(_ folder: URL, root: URL, keep: Int) {
        let own = list(folder).filter { $0.manifest.root == root.standardizedFileURL.path }
        for old in own.filter({ $0.manifest.kind == .automatic }).dropFirst(max(1, keep)) + own.filter({ $0.manifest.kind == .beforeRestore }).dropFirst(3) { try? FileManager.default.removeItem(at: old.url) }
    }

    // MARK: Preview
    public struct Part: Identifiable, Equatable, Sendable {
        public let id: String, title: String, symbol: String
        /// In the backup but not here now · different here · the same · only here now (these always stay).
        public var missing: [String] = [], changed: [String] = [], same = 0, onlyHere = 0
        public var differs: Bool { !missing.isEmpty || !changed.isEmpty }
    }
    static let settings: [String: (String, String)] = ["playlists": ("Playlists", "list.bullet"), "media": ("Media bin", "photo.stack"), "timers": ("Timers", "timer"), "messages": ("Messages", "text.bubble"), "props": ("Props", "square.on.square"), "macros": ("Macros", "bolt"), "masks": ("Masks", "theatermasks"),
        "external-libraries": ("Linked libraries", "externaldrive"), "clear-groups": ("Clear groups", "xmark.circle"), "screens": ("Screens", "display.2"), "looks": ("Looks", "square.grid.3x3"), "stage-layouts": ("Stage layouts", "person.wave.2"), "groups": ("Group names", "tag"), "labels": ("Slide labels", "bookmark"), "bibles": ("List of Bibles", "book.closed"), "interchange": ("Import and backup settings", "arrow.left.arrow.right"), "media-rules": ("Added files", "photo.on.rectangle")]
    /// Settings files name the same thing with different words, so the content is compared, not the bytes.
    static func localised(_ d: Data, from old: String, to new: String) -> Data {
        guard old != new, let s = String(data: d, encoding: .utf8) else { return d }
        func esc(_ x: String) -> String { x.replacingOccurrences(of: "/", with: "\\/") }
        return Data(s.replacingOccurrences(of: esc(old + "/"), with: esc(new + "/")).replacingOccurrences(of: old + "/", with: new + "/").utf8)
    }
    public static func compare(_ b: BackupFile, with root: URL) throws -> [Part] {
        let zip = try ZipReader(url: b.url); try zip.checkPaths()
        let here = Dictionary(uniqueKeysWithValues: sources(root, media: b.manifest.hasMedia).map { ($0.path.precomposedStringWithCanonicalMapping, $0) }), new = root.standardizedFileURL.path
        var parts: [Part] = [Part(id: "Libraries", title: "Presentations", symbol: "books.vertical"), Part(id: "Themes", title: "Themes", symbol: "paintpalette"), Part(id: "Bibles", title: "Bibles", symbol: "book.closed"), Part(id: "Media", title: "Media files", symbol: "photo.on.rectangle")], lists: [Part] = [], seen: Set<String> = []
        for e in zip.entries where !e.isDirectory && e.name != "backup.json" {
            let key = e.name.precomposedStringWithCanonicalMapping, path = e.name.components(separatedBy: "/"); seen.insert(key)
            let now = here[key]
            if path[0] == "Settings" {
                let id = (path.last! as NSString).deletingPathExtension, t = settings[id] ?? (id.replacingOccurrences(of: "-", with: " ").capitalized(with: nil), "gearshape")
                var p = Part(id: e.name, title: t.0, symbol: t.1)
                if let now { if same(localised(try zip.data(e), from: b.manifest.root, to: new), try Data(contentsOf: now.url)) { p.same = 1 } else { p.changed = [t.0] } } else { p.missing = [t.0] }
                lists.append(p); continue
            }
            guard let i = parts.firstIndex(where: { $0.id == path[0] }) else { continue }
            let name = path[0] == "Themes" ? path.dropFirst().dropLast().joined(separator: "/") : ((path.dropFirst().joined(separator: "/")) as NSString).deletingPathExtension
            if let now { if now.bytes == e.size, now.bytes > 64 << 20 || crc(now.url) == e.crc { parts[i].same += 1 } else if parts[i].changed.last != name { parts[i].changed.append(name) } } else if parts[i].missing.last != name { parts[i].missing.append(name) }
        }
        for k in here.keys where !seen.contains(k) { if let i = parts.firstIndex(where: { k.hasPrefix($0.id + "/") }) { parts[i].onlyHere += 1 } }
        return parts.filter { $0.differs || $0.same > 0 } + lists.sorted { $0.title < $1.title }
    }
    private static func same(_ a: Data, _ b: Data) -> Bool {
        a == b || canonical(a) == canonical(b)
    }
    /// Sets and dictionaries are written in a new order every time, so lists of plain values and lists of key, value, key, value are sorted before comparing.
    static func canonical(_ d: Data) -> Data {
        func text(_ x: Any) -> String { (try? JSONSerialization.data(withJSONObject: x, options: [.sortedKeys, .fragmentsAllowed])).flatMap { String(data: $0, encoding: .utf8) } ?? "" }
        func sorted(_ x: Any) -> Any {
            if let o = x as? [String: Any] { return o.mapValues(sorted) }
            guard let l = (x as? [Any])?.map(sorted) else { return x }
            if l.allSatisfy({ !($0 is [Any]) && !($0 is [String: Any]) }) { return l.map(text).sorted() }
            if l.count % 2 == 0, stride(from: 0, to: l.count, by: 2).allSatisfy({ l[$0] is String && !(l[$0 + 1] is String) }) { return stride(from: 0, to: l.count, by: 2).map { text(l[$0]) + text(l[$0 + 1]) }.sorted() }
            return l
        }
        guard let x = try? JSONSerialization.jsonObject(with: d, options: .fragmentsAllowed) else { return d }
        return Data(text(sorted(x)).utf8)
    }
    static func crc(_ u: URL) -> UInt32? {
        guard let h = try? FileHandle(forReadingFrom: u) else { return nil }
        defer { try? h.close() }
        var c = crc32(0, nil, 0)
        while let d = try? h.read(upToCount: 1 << 20), !d.isEmpty { c = d.withUnsafeBytes { crc32(c, $0.bindMemory(to: Bytef.self).baseAddress, uInt(d.count)) } }
        return UInt32(truncatingIfNeeded: c)
    }
}

/// Makes backups on time and puts them back.
@MainActor public final class BackupKeeper: ObservableObject {
    @Published public private(set) var files: [BackupFile] = []
    @Published public private(set) var isWorking = false
    @Published public private(set) var lastError: String?
    private let context: AppContext, settings: Store<InterchangeSettings>, shelf: BibleShelf
    private var timer: Timer?, later: [URL: Data] = [:], observer: NSObjectProtocol?
    private var ws: Workspace { context.workspace }
    private var root: URL { ws.root }
    init(_ c: AppContext, settings: Store<InterchangeSettings>, shelf: BibleShelf) { context = c; self.settings = settings; self.shelf = shelf }
    private var options: InterchangeSettings { settings.items.first ?? InterchangeSettings() }
    public var folder: URL { options.backupFolder.map { URL(fileURLWithPath: $0) } ?? Backups.folder(root) }

    /// The first look comes a minute after the start, so opening the app stays quick.
    func start() {
        timer = Timer.scheduledTimer(withTimeInterval: 60, repeats: true) { [weak self] _ in MainActor.assumeIsolated { self?.tick() } }
        timer?.tolerance = 20
    }
    private var checked = Date.distantPast
    private func tick() {
        guard Date().timeIntervalSince(checked) > 540, !context.live.audienceEnabled else { return } // nothing heavy during a show
        checked = Date()
        Task { await runIfDue() }
    }
    func refresh() async { let f = folder; files = await Task.detached(priority: .userInitiated) { Backups.list(f) }.value }
    /// A backup is due when the time has come and something has changed since the last one.
    @discardableResult func runIfDue(now: Date = Date()) async -> BackupFile? {
        guard let every = options.backupSchedule.interval, !isWorking else { return nil }
        await refresh()
        let last = files.first { $0.manifest.kind != .beforeRestore && $0.manifest.root == root.standardizedFileURL.path }
        if let last, now.timeIntervalSince(last.created) < every { return nil }
        saveEverything()
        let r = root, media = options.backupIncludesMedia
        if let last, last.manifest.hasMedia == media, await Task.detached(priority: .utility, operation: { Backups.fingerprint(Backups.sources(r, media: media)) }).value == last.manifest.fingerprint { return nil }
        return try? await make(.automatic)
    }
    private func saveEverything() {
        context.documents.saveAll()
        ws.playlists.save(); ws.media.save(); ws.timers.save(); ws.messages.save(); ws.props.save(); ws.macros.save(); ws.clearGroups.save(); ws.screens.save(); ws.looks.save(); ws.masks.save(); ws.stageLayouts.save(); ws.slideLabels.save(); shelf.list.save(); settings.save()
    }
    @discardableResult func make(_ kind: BackupManifest.Kind, progress: @escaping @Sendable (Progress) -> Void = { _ in }) async throws -> BackupFile {
        guard !isWorking else { throw CancellationError() }
        isWorking = true; defer { isWorking = false }
        saveEverything()
        let r = root, f = folder, media = kind != .beforeRestore && options.backupIncludesMedia, keep = options.backupLimit
        let work = Task.detached(priority: kind == .automatic ? .background : .userInitiated) { () throws -> BackupFile in
            let b = try Backups.make(r, to: f, kind: kind, media: media, progress: progress)
            Backups.prune(f, root: r, keep: keep)
            return b
        }
        do { let b = try await withTaskCancellationHandler { try await work.value } onCancel: { work.cancel() }; lastError = nil; await refresh(); return b }
        catch { if !(error is CancellationError) { lastError = error.localizedDescription }; throw error }
    }
    /// The file goes to the Trash.
    func delete(_ b: BackupFile) { try? FileManager.default.trashItem(at: b.url, resultingItemURL: nil); files.removeAll { $0.id == b.id } }

    /// Puts chosen parts back. What was made since the backup stays, and the present state is backed up first.
    func restore(_ b: BackupFile, parts: Set<String>, progress: @escaping (Progress) -> Void = { _ in }) async -> Report {
        var report = Report("Restore")
        do {
            progress(Progress("Saving the present state")); let safety = try await make(.beforeRestore)
            report.add(.note, "The state before this restore is kept", safety.url.lastPathComponent)
        } catch { report.add(.failed, "The present state could not be saved, so nothing was changed", error.localizedDescription); return report }
        let zip: ZipReader
        do { zip = try ZipReader(url: b.url); try zip.checkPaths() } catch { report.add(.failed, b.url.lastPathComponent, error.localizedDescription); return report }
        let here = Dictionary(uniqueKeysWithValues: Backups.sources(root, media: b.manifest.hasMedia).map { ($0.path.precomposedStringWithCanonicalMapping, $0) }), new = root.standardizedFileURL.path
        var back: [String: Int] = [:], restart: [String] = []
        let entries = zip.entries.filter { !$0.isDirectory && parts.contains($0.name.hasPrefix("Settings/") ? $0.name : $0.name.components(separatedBy: "/")[0]) }
        for (i, e) in entries.enumerated() {
            if Task.isCancelled { report.cancelled = true; break }
            if i % 5 == 0 { progress(Progress("Restoring", i, entries.count)) }
            let target = root.appendingPathComponent(e.name), now = here[e.name.precomposedStringWithCanonicalMapping]
            do {
                if e.name.hasPrefix("Settings/") {
                    let d = Backups.localised(try zip.data(e), from: b.manifest.root, to: new), id = (target.lastPathComponent as NSString).deletingPathExtension
                    guard (try? JSONSerialization.jsonObject(with: d, options: .fragmentsAllowed)) != nil else { throw ArchiveError.damaged(target.lastPathComponent) }
                    if try adopt(id, d) { back["list", default: 0] += 1 } else { try d.write(to: target, options: .atomic); later[target] = d; restart.append(Backups.settings[id]?.0 ?? id.replacingOccurrences(of: "-", with: " ").capitalized) }
                    continue
                }
                if let now, now.bytes == e.size, await Task.detached(operation: { Backups.crc(now.url) }).value == e.crc { continue }
                let to = now?.url ?? target
                try await Task.detached(priority: .userInitiated) { try zip.extract(e, to: to) }.value
                if to.pathExtension.lowercased() == "pro" { try? context.documents.opened(to)?.reloadFromDisk() }
                back[e.name.components(separatedBy: "/")[0], default: 0] += 1
            } catch { report.add(.failed, e.name, error.localizedDescription) }
        }
        ws.reloadLibraries()
        for (k, word) in [("Libraries", "presentation"), ("Themes", "theme file"), ("Bibles", "Bible"), ("Media", "media file"), ("list", "list")] { if let n = back[k] { report.add(.done, "\(plural(n, word)) put back") } }
        if !restart.isEmpty { writeAtQuit(); report.add(.note, "Quit and open Amvon again to use the restored settings", restart.sorted().joined(separator: ", ")) }
        if back.isEmpty, restart.isEmpty, report.count(.failed) == 0 { report.add(.done, "Everything chosen was already the same") }
        return report
    }
    /// Lists held in memory are replaced there too. False means another part of the app owns the file and reads it at the next start.
    private func adopt(_ id: String, _ d: Data) throws -> Bool {
        func put<T: Codable & Equatable>(_ s: Store<T>) throws -> Bool { s.items = try JSONDecoder().decode([T].self, from: d); s.save(); return true }
        switch id {
        case "playlists": return try put(ws.playlists); case "media": return try put(ws.media); case "timers": return try put(ws.timers); case "messages": return try put(ws.messages); case "props": return try put(ws.props); case "macros": return try put(ws.macros)
        case "masks": return try put(ws.masks); case "external-libraries": return try put(ws.externalLibraries); case "clear-groups": return try put(ws.clearGroups); case "screens": return try put(ws.screens); case "stage-layouts": return try put(ws.stageLayouts)
        case "looks":
            let ok = try put(ws.looks)
            if !ws.looks.items.contains(where: { $0.id == context.live.lookID }) { context.live.lookID = ws.looks.items.first?.id }
            return ok
        case "groups": return try put(ws.groupColors); case "labels": return try put(ws.slideLabels); case "bibles": return try put(shelf.list); case "interchange": return try put(settings); case "media-rules": return try put(ws.mediaRules)
        default: return false
        }
    }
    /// Other parts of the app may save their old settings once more before quitting.
    private func writeAtQuit() {
        guard observer == nil else { return }
        observer = NotificationCenter.default.addObserver(forName: NSApplication.willTerminateNotification, object: nil, queue: nil) { [weak self] _ in MainActor.assumeIsolated { for (u, d) in self?.later ?? [:] { try? d.write(to: u, options: .atomic) } } }
    }
}

/// Settings of this module, one record in its own file.
public struct InterchangeSettings: Codable, Equatable, Sendable {
    public enum Schedule: String, Codable, CaseIterable, Sendable { case off, hourly, daily, weekly
        public var title: String { switch self { case .off: "Off"; case .hourly: "Hourly"; case .daily: "Daily"; case .weekly: "Weekly" } }
        var interval: Double? { switch self { case .off: nil; case .hourly: 3600; case .daily: 86_400; case .weekly: 604_800 } } }
    public var backupSchedule = Schedule.daily, backupLimit = 14, backupIncludesMedia = false, backupFolder: String?
    public var lyrics = LyricOptions(), lyricTheme: ThemeReference?, library = "", export = ExportOptions(), scripture = ScriptureOptions()
    public var powerPoint = PowerPoint.Mode.layout, fillsPictures = false, filePolicy = ConflictPolicy.keepBoth
    public var bible: UUID?, secondBible: UUID?, recentPassages: [String] = [], mediaFolders: [String] = [], bibleSite = BibleSite.home
    public init() {}
    /// Fields added in later versions get their defaults.
    public init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self), n = InterchangeSettings()
        func v<T: Decodable>(_ k: CodingKeys, _ x: T) -> T { (try? c.decodeIfPresent(T.self, forKey: k)) ?? x }
        backupSchedule = v(.backupSchedule, n.backupSchedule); backupLimit = v(.backupLimit, n.backupLimit); backupIncludesMedia = v(.backupIncludesMedia, n.backupIncludesMedia); backupFolder = v(.backupFolder, nil as String?)
        lyrics = v(.lyrics, n.lyrics); lyricTheme = v(.lyricTheme, nil as ThemeReference?); library = v(.library, n.library); export = v(.export, n.export); scripture = v(.scripture, n.scripture)
        powerPoint = v(.powerPoint, n.powerPoint); fillsPictures = v(.fillsPictures, n.fillsPictures); filePolicy = v(.filePolicy, n.filePolicy)
        bible = v(.bible, nil as UUID?); secondBible = v(.secondBible, nil as UUID?); recentPassages = v(.recentPassages, []); mediaFolders = v(.mediaFolders, []); bibleSite = v(.bibleSite, n.bibleSite)
    }
}
