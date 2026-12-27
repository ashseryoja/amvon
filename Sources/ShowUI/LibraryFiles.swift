import AppKit
import AVFoundation
import Core
import ProFormat
import UniformTypeIdentifiers

enum LibraryError: LocalizedError {
    case nameTaken(String), emptyName, unsaved(String)
    var errorDescription: String? {
        switch self {
        case .nameTaken(let n): "There is already something called “\(n)” there. Choose another name."
        case .emptyName: "Type a name first."
        case .unsaved(let n): "“\(n)” has changes that could not be saved. Open it and choose Reload or Save a copy first."
        }
    }
}

/// Work with presentation files. Everything that points at a file, such as playlists and what is on air, follows when it moves.
@MainActor struct LibraryFiles {
    let context: AppContext
    private var fm: FileManager { .default }

    /// A name that is safe as a file name.
    static func clean(_ name: String) throws -> String {
        var n = name.replacingOccurrences(of: "/", with: "-").replacingOccurrences(of: ":", with: "-").trimmingCharacters(in: .whitespacesAndNewlines)
        while n.hasPrefix(".") { n.removeFirst() }
        guard !n.isEmpty else { throw LibraryError.emptyName }
        return String(n.prefix(180))
    }
    static func free(_ name: String, in folder: URL) -> URL {
        var url = folder.appendingPathComponent(name + ".pro"), n = 2
        while FileManager.default.fileExists(atPath: url.path) { url = folder.appendingPathComponent("\(name) \(n).pro"); n += 1 }
        return url
    }
    func create(_ name: String, in library: Library, size: ProSize) throws -> PresentationDocument {
        let url = Self.free(try Self.clean(name), in: library.url)
        var p = ProPresentation(name: url.deletingPathExtension().lastPathComponent, size: size)
        if let first = context.workspace.groupColors.items.first { p.groups[0].restyle(first) }
        try p.encoded().write(to: url, options: .withoutOverwriting)
        return try context.documents.document(url)
    }
    func rename(_ url: URL, to name: String) throws -> URL {
        let n = try Self.clean(name), to = url.deletingLastPathComponent().appendingPathComponent(n + ".pro")
        guard to.lastPathComponent != url.lastPathComponent else { return url }
        // Changing only the case of letters is the same file on most disks.
        if fm.fileExists(atPath: to.path), to.path.lowercased() != url.path.lowercased() { throw LibraryError.nameTaken(n) }
        let d = try context.documents.document(url)
        d.edit("Rename") { $0.name = n }
        try relocate(url, to: to)
        return to
    }
    func move(_ url: URL, to library: Library) throws -> URL {
        let to = library.url.appendingPathComponent(url.lastPathComponent)
        guard to.standardizedFileURL != url.standardizedFileURL else { return url }
        if fm.fileExists(atPath: to.path) { throw LibraryError.nameTaken(url.deletingPathExtension().lastPathComponent) }
        try relocate(url, to: to)
        return to
    }
    func duplicate(_ url: URL, to library: Library? = nil) throws -> URL {
        context.documents.opened(url)?.saveNow()
        let base = url.deletingPathExtension().lastPathComponent, folder = library?.url ?? url.deletingLastPathComponent()
        let to = Self.free(library == nil ? base + " copy" : base, in: folder)
        var p = try ProPresentation(data: Data(contentsOf: url))
        p.id = newProID(); p.name = to.deletingPathExtension().lastPathComponent
        try p.encoded().write(to: to, options: .withoutOverwriting)
        return to
    }
    func saveCopy(of d: PresentationDocument) throws -> PresentationDocument {
        var p = d.content
        let to = Self.free(d.url.deletingPathExtension().lastPathComponent + " copy", in: d.url.deletingLastPathComponent())
        p.id = newProID(); p.name = to.deletingPathExtension().lastPathComponent
        try p.encoded().write(to: to, options: .withoutOverwriting)
        return try context.documents.document(to)
    }
    /// Moves files to the Trash and returns where they went.
    @discardableResult func trash(_ urls: [URL]) throws -> [URL] {
        try urls.compactMap { url in
            if let d = context.documents.opened(url) { d.saveNow(); context.documents.close(url) }
            var out: NSURL?
            try fm.trashItem(at: url, resultingItemURL: &out)
            return out as URL?
        }
    }
    private func relocate(_ from: URL, to: URL) throws {
        let d = context.documents.opened(from)
        if let d { d.saveNow(); if d.lastError != nil { throw LibraryError.unsaved(from.deletingPathExtension().lastPathComponent) } }
        let was = from.standardizedFileURL
        try fm.moveItem(at: from, to: to)
        try follow(was, to)
    }
    /// `from` has to be a standardized address taken while the file was still there: links in a path are only resolved for files that exist.
    private func follow(_ from: URL, _ to: URL) throws {
        let docs = context.documents, old = docs.opened(from), wasCurrent = old != nil && docs.current === old, arrangement = old?.arrangement
        let a = from, b = to.standardizedFileURL
        for i in context.workspace.playlists.items.indices {
            for j in context.workspace.playlists.items[i].items.indices {
                if case .presentation(let path, let arr) = context.workspace.playlists.items[i].items[j].content, URL(fileURLWithPath: path).standardizedFileURL == a {
                    let item = context.workspace.playlists.items[i].items[j]
                    if item.name == from.deletingPathExtension().lastPathComponent { context.workspace.playlists.items[i].items[j].name = to.deletingPathExtension().lastPathComponent }
                    context.workspace.playlists.items[i].items[j].content = .presentation(path: b.path, arrangement: arr)
                }
            }
        }
        let onAir = context.live.slide?.document == a, announced = context.live.announcement?.document == a
        docs.close(from)
        guard old != nil else { return }
        let new = try docs.document(to); new.arrangement = arrangement
        if onAir { context.live.slide?.document = new.url }
        if announced { context.live.announcement?.document = new.url }
        if wasCurrent { docs.current = new }
    }

    // MARK: Libraries
    func createLibrary(_ name: String) throws -> Library {
        let n = try Self.clean(name), url = context.workspace.librariesURL.appendingPathComponent(n, isDirectory: true)
        guard !fm.fileExists(atPath: url.path) else { throw LibraryError.nameTaken(n) }
        try fm.createDirectory(at: url, withIntermediateDirectories: true)
        context.workspace.reloadLibraries()
        return Library(name: n, url: url)
    }
    func addExternal(_ url: URL) {
        let u = url.standardizedFileURL, list = context.workspace.externalLibraries
        if !list.items.contains(where: { $0.standardizedFileURL == u }), !context.workspace.libraries.contains(where: { $0.url.standardizedFileURL == u }) { list.items.append(u) }
        context.workspace.reloadLibraries()
    }
    func removeExternal(_ l: Library) { context.workspace.externalLibraries.items.removeAll { $0.standardizedFileURL == l.url.standardizedFileURL }; context.workspace.reloadLibraries() }
    func renameLibrary(_ l: Library, to name: String) throws -> Library {
        let n = try Self.clean(name), to = l.url.deletingLastPathComponent().appendingPathComponent(n, isDirectory: true)
        guard n != l.name else { return l }
        if fm.fileExists(atPath: to.path), to.path.lowercased() != l.url.path.lowercased() { throw LibraryError.nameTaken(n) }
        let files = context.workspace.presentations(in: l).map(\.standardizedFileURL)
        for f in files { if let d = context.documents.opened(f) { d.saveNow(); if d.lastError != nil { throw LibraryError.unsaved(f.deletingPathExtension().lastPathComponent) } } }
        try fm.moveItem(at: l.url, to: to)
        for f in files { try follow(f, to.appendingPathComponent(f.lastPathComponent)) }
        context.workspace.reloadLibraries()
        return Library(name: n, url: to)
    }
    func trashLibrary(_ l: Library) throws {
        for f in context.workspace.presentations(in: l) { if let d = context.documents.opened(f) { d.saveNow(); context.documents.close(f) } }
        try fm.trashItem(at: l.url, resultingItemURL: nil)
        context.workspace.reloadLibraries()
    }
}

/// Media files as slides and playlists take them.
enum MediaFiles {
    static func kind(_ url: URL) -> MediaItem.Kind? {
        guard let t = UTType(filenameExtension: url.pathExtension) else { return nil }
        return t.conforms(to: .image) ? .image : t.conforms(to: .audio) ? .audio : t.conforms(to: .movie) || t.conforms(to: .video) ? .video : nil
    }
    static func item(_ url: URL) -> MediaItem? { kind(url).map { var m = MediaItem(name: url.deletingPathExtension().lastPathComponent, path: url.path, kind: $0); if $0 == .audio { m.playback = .stop }; return m } }
    static func size(_ m: MediaItem) -> ProSize? {
        let url = URL(fileURLWithPath: m.path)
        switch m.kind {
        case .image:
            guard let s = CGImageSourceCreateWithURL(url as CFURL, nil), let p = CGImageSourceCopyPropertiesAtIndex(s, 0, nil) as? [CFString: Any],
                  let w = p[kCGImagePropertyPixelWidth] as? Double, let h = p[kCGImagePropertyPixelHeight] as? Double else { return nil }
            return ProSize(w, h)
        case .video:
            // The size of the first frame, already turned the right way.
            let g = AVAssetImageGenerator(asset: AVURLAsset(url: url)); g.appliesPreferredTrackTransform = true
            return (try? g.copyCGImage(at: .zero, actualTime: nil)).map { ProSize(Double($0.width), Double($0.height)) }
        default: return nil
        }
    }
}

/// Reports changes below some folders, whoever makes them.
final class FolderWatcher {
    private var stream: FSEventStreamRef?
    private let changed: @MainActor () -> Void
    private var paths: [String] = []
    init(_ changed: @escaping @MainActor () -> Void) { self.changed = changed }
    deinit { stop() }
    func watch(_ urls: [URL]) {
        let new = urls.map(\.path).sorted()
        guard new != paths else { return }
        stop(); paths = new
        guard !new.isEmpty else { return }
        var ctx = FSEventStreamContext(version: 0, info: Unmanaged.passUnretained(self).toOpaque(), retain: nil, release: nil, copyDescription: nil)
        let call: FSEventStreamCallback = { _, info, _, _, _, _ in
            guard let info else { return }
            let me = Unmanaged<FolderWatcher>.fromOpaque(info).takeUnretainedValue()
            MainActor.assumeIsolated { me.changed() }
        }
        stream = FSEventStreamCreate(nil, call, &ctx, new as CFArray, FSEventStreamEventId(kFSEventStreamEventIdSinceNow), 0.4, FSEventStreamCreateFlags(kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagWatchRoot))
        if let stream { FSEventStreamSetDispatchQueue(stream, .main); FSEventStreamStart(stream) }
    }
    private func stop() { if let stream { FSEventStreamStop(stream); FSEventStreamInvalidate(stream); FSEventStreamRelease(stream) }; stream = nil }
}
