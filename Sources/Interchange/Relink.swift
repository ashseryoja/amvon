import Foundation
import Core
import ProFormat

/// A place that refers to a media file.
public enum MediaUse: Hashable, Sendable {
    case presentation(URL), mediaList(String), playlist(String), prop(String), mask(String), macro(String)
    public var title: String {
        switch self { case .presentation(let u): u.deletingPathExtension().lastPathComponent; case .mediaList(let n): "“\(n)” in the media bin"; case .playlist(let n): "Playlist “\(n)”"; case .prop(let n): "Prop “\(n)”"; case .mask(let n): "Mask “\(n)”"; case .macro(let n): "Macro “\(n)”" }
    }
}

/// Every media file the workspace refers to, and whether it can be found.
public struct MediaScan: Sendable {
    public struct Item: Identifiable, Sendable {
        public var reference: MediaLink.Reference, uses: [MediaUse]
        /// The file in use: at the stored place, or one with the same name in the workspace's media folder.
        public var found: URL?, bytes: Int64 = 0
        public var id: String { MediaScan.key(reference.url) }
        public var name: String { reference.url.lastPathComponent }
    }
    public var items: [Item] = [], presentations = 0, damaged: [String] = []
    /// Libraries inside a ProPresenter folder. Amvon does not write there.
    public var readOnly: [String] = []
    public var missing: [Item] { items.filter { $0.found == nil } }
    static func key(_ u: URL) -> String { u.standardizedFileURL.path.precomposedStringWithCanonicalMapping }

    /// What has to be looked through, taken on the main thread.
    public struct Input: Sendable {
        var presentations: [URL] = [], entries: [(use: MediaUse, media: [MediaLink.Reference])] = [], readOnly: [String] = [], mediaFolder: URL
        @MainActor public init(_ ws: Workspace) {
            mediaFolder = ws.mediaURL
            for l in ws.libraries { if ProPresenterSource.contains(l.url) { readOnly.append(l.name) } else { presentations += ws.presentations(in: l) } }
            func item(_ i: MediaItem) -> MediaLink.Reference { .init(url: URL(fileURLWithPath: i.path), kind: i.kind == .audio ? .audio : i.kind == .video ? .video : .image) }
            func slide(_ d: Data) -> [MediaLink.Reference] { ((try? MediaLink.references(in: d)) ?? []) }
            for l in ws.media.items { entries.append((.mediaList(l.name), l.items.filter { $0.kind != .input }.map(item))) }
            for p in ws.playlists.items { entries.append((.playlist(p.name), p.items.compactMap { if case .media(let path) = $0.content { let u = URL(fileURLWithPath: path); return .init(url: u, kind: .init(extension: u.pathExtension)) } else { return nil } })) }
            for p in ws.props.items { entries.append((.prop(p.name), slide(p.slide))) }
            for m in ws.masks.items { entries.append((.mask(m.name), slide(m.slide))) }
            for m in ws.macros.items { entries.append((.macro(m.name), m.commands.compactMap { switch $0 { case .media(let i), .audio(let i): i.kind == .input ? nil : item(i); default: nil } })) }
        }
    }
    public static func run(_ input: Input, isCancelled: () -> Bool = { false }, progress: (Progress) -> Void = { _ in }) -> MediaScan {
        var out = MediaScan(), index: [String: Int] = [:]
        func add(_ r: MediaLink.Reference, _ use: MediaUse) {
            guard r.url.isFileURL, r.kind != .other else { return }
            let k = key(r.url)
            if let i = index[k] {
                if out.items[i].uses.last != use { out.items[i].uses.append(use) }
                if out.items[i].reference.pixels == nil { out.items[i].reference.pixels = r.pixels }; if out.items[i].reference.duration == nil { out.items[i].reference.duration = r.duration }
            } else {
                let file = Exporter.resolve(r.url, mediaFolder: input.mediaFolder)
                index[k] = out.items.count
                out.items.append(Item(reference: r, uses: [use], found: file, bytes: Int64((try? file?.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? 0)))
            }
        }
        out.readOnly = input.readOnly
        for (i, u) in input.presentations.enumerated() {
            if isCancelled() { break }
            if i % 10 == 0 { progress(Progress("Reading presentations", i, input.presentations.count)) }
            autoreleasepool {
                guard let d = try? Data(contentsOf: u), let r = try? MediaLink.references(in: d) else { out.damaged.append(u.deletingPathExtension().lastPathComponent); return }
                out.presentations += 1
                for x in r { add(x, .presentation(u)) }
            }
        }
        for e in input.entries { for r in e.media { add(r, e.use) } }
        out.items.sort { ($0.found == nil ? 0 : 1, -$0.uses.count, $0.name) < ($1.found == nil ? 0 : 1, -$1.uses.count, $1.name) }
        return out
    }
}
extension ProPresenterSource {
    /// Whether a folder belongs to ProPresenter's own data.
    static func contains(_ u: URL) -> Bool {
        let p = u.resolvingSymlinksInPath().path + "/"
        return p.contains("/Application Support/RenewedVision/") || discover().contains { p.hasPrefix($0.root.resolvingSymlinksInPath().path + "/") }
    }
}

@MainActor public enum Relinker {
    /// Points every use of the given files somewhere else. Presentations are changed as documents, so they get a backup and a check after writing.
    public static func apply(_ map: [String: URL], scan: MediaScan, context: AppContext, title: String = "Relink media", progress: @escaping (Progress) -> Void = { _ in }) async -> Report {
        var report = Report(title)
        let ws = context.workspace
        func target(_ u: URL) -> URL? { map[MediaScan.key(u)] }
        func moved(_ i: MediaItem) -> MediaItem { var i = i; if i.kind != .input, let u = target(URL(fileURLWithPath: i.path)) { i.path = u.path }; return i }
        func slide(_ d: Data) -> Data { guard var w = try? WireMessage(data: d), MediaLink.replace(in: &w, target) > 0 else { return d }; return w.encoded() }

        var files: [URL] = [], seen: Set<URL> = []
        for i in scan.items where map[i.id] != nil { for case .presentation(let u) in i.uses where seen.insert(u).inserted { files.append(u) } }
        var changed = 0
        for (i, u) in files.enumerated() {
            if Task.isCancelled { report.cancelled = true; break }
            progress(Progress("Changing presentations", i, files.count))
            if i % 20 == 19 { await Task.yield() }
            let wasOpen = context.documents.opened(u) != nil
            do {
                let d = try context.documents.document(u)
                d.edit(title) { MediaLink.replace(in: &$0, target) }
                try d.save(); changed += 1
                if !wasOpen { context.documents.close(u) }
            } catch { report.add(.failed, u.deletingPathExtension().lastPathComponent, error.localizedDescription); if !wasOpen { context.documents.close(u) } }
        }
        if !report.cancelled {
            var places = 0
            func update<T: Codable & Equatable>(_ s: Store<T>, _ f: (T) -> T) { let new = s.items.map(f); places += zip(new, s.items).filter { $0 != $1 }.count; if new != s.items { s.items = new; s.save() } }
            update(ws.media) { var l = $0; l.items = l.items.map(moved); return l }
            update(ws.playlists) { var p = $0; p.items = p.items.map { var i = $0; if case .media(let path) = i.content, let u = target(URL(fileURLWithPath: path)) { i.content = .media(path: u.path) }; return i }; return p }
            update(ws.props) { var p = $0; p.slide = slide(p.slide); return p }
            update(ws.masks) { var m = $0; m.slide = slide(m.slide); return m }
            update(ws.macros) { var m = $0; m.commands = m.commands.map { switch $0 { case .media(let i): .media(moved(i)); case .audio(let i): .audio(moved(i)); default: $0 } }; return m }
            if places > 0 { report.add(.done, "\(plural(places, "other place")) updated", "Media bin, playlists, props, masks and macros.") }
        }
        if changed > 0 { report.add(.done, "\(plural(changed, "presentation")) changed", "The versions from before are in Backups.") }
        return report
    }
    /// Copies files the workspace uses from anywhere on the disk into its media folder and points everything at the copies.
    public static func gather(_ scan: MediaScan, context: AppContext, progress: @escaping @MainActor (Progress) -> Void = { _ in }) async -> Report {
        let folder = context.workspace.mediaURL, backups = context.workspace.backupsURL, base = MediaScan.key(folder) + "/"
        let outside = scan.items.filter { i in i.found.map { !MediaScan.key($0).hasPrefix(base) || MediaScan.key($0) != i.id } ?? false }
        var report = Report("Gather media"), map: [String: URL] = [:], copied = 0, bytes: Int64 = 0
        let need = outside.filter { !MediaScan.key($0.found!).hasPrefix(base) }.reduce(0) { $0 + $1.bytes }
        if let free = try? folder.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey]).volumeAvailableCapacityForImportantUsage, free > 0, need > free - (1 << 30) {
            report.add(.failed, "Not enough space on the disk", "\(ByteCountFormatter.string(fromByteCount: need, countStyle: .file)) are needed and \(ByteCountFormatter.string(fromByteCount: free, countStyle: .file)) are free. Nothing was copied."); return report
        }
        for (i, x) in outside.enumerated() {
            if Task.isCancelled { report.cancelled = true; break }
            progress(Progress("Copying media", i, outside.count))
            let file = x.found!
            if MediaScan.key(file).hasPrefix(base) { map[x.id] = file; continue } // already here, only the stored place is old
            do {
                switch try await Task.detached(priority: .userInitiated, operation: { try SafeCopy.copy(file, to: folder, policy: .keepBoth, backups: backups) }).value {
                case .copied(let u), .replaced(let u): map[x.id] = u; copied += 1; bytes += x.bytes
                case .identical(let u), .kept(let u): map[x.id] = u
                }
            } catch { report.add(.failed, x.name, error.localizedDescription) }
        }
        if copied > 0 { report.add(.done, "\(plural(copied, "file")) copied", ByteCountFormatter.string(fromByteCount: bytes, countStyle: .file)) }
        if map.isEmpty { if report.lines.isEmpty { report.add(.done, "All media is already in the workspace") }; return report }
        // Whatever was copied is linked even after a cancel, so no copy is left unused.
        let links = await Task { await apply(map, scan: scan, context: context, title: "Gather media", progress: progress) }.value
        report.lines += links.lines
        return report
    }
}
