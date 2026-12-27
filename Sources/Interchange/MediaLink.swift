import AVFoundation
import AppKit
import Core
import ProFormat

/// Finds and changes the file references inside presentations, props and themes, wherever they are stored.
/// Only the messages around a changed reference are rewritten; everything else keeps its exact bytes.
public enum MediaLink {
    public enum Kind: String, Codable, Sendable { case image, video, audio, other
        public var title: String { switch self { case .image: "Picture"; case .video: "Video"; case .audio: "Audio"; case .other: "File" } }
        public var symbol: String { switch self { case .image: "photo"; case .video: "film"; case .audio: "waveform"; case .other: "doc" } }
        public init(extension e: String) {
            switch e.lowercased() {
            case "jpg", "jpeg", "png", "gif", "heic", "heif", "tif", "tiff", "bmp", "webp", "psd", "pdf", "svg": self = .image
            case "mp4", "mov", "m4v", "avi", "mkv", "mpg", "mpeg", "wmv", "webm", "mts": self = .video
            case "mp3", "m4a", "wav", "aif", "aiff", "aac", "flac", "ogg", "caf": self = .audio
            default: self = .other
            }
        }
    }
    public struct Reference: Hashable, Sendable { public var url: URL; public var kind: Kind; public var pixels: ProSize?; public var duration: Double? }

    private static let marker = Data("file:".utf8), rtf = Data("{\\rtf".utf8)
    /// A stored location: field 1 is an absolute file URL, field 3 the system it was written on.
    static func url(_ m: WireMessage) -> URL? {
        guard let s = m.string(1), s.hasPrefix("file:"), m.has(3) || m.has(4) || m.has(5) || m.fields.count == 1 else { return nil }
        return URL(string: s) ?? URL(fileURLWithPath: String(s.dropFirst(s.hasPrefix("file://") ? 7 : 5)))
    }
    public static func references(in m: WireMessage) -> [Reference] {
        var found: [URL: Reference] = [:], order: [URL] = []
        func add(_ r: Reference) { if let old = found[r.url] { if old.pixels == nil, r.pixels != nil { found[r.url] = r } } else { found[r.url] = r; order.append(r.url) } }
        func walk(_ m: WireMessage) {
            if let file = m.message(2).flatMap(url) {
                let size = (m.at(5, 1, 5) ?? m.at(6, 1, 5)).map { ProSize($0.double(1) ?? 0, $0.double(2) ?? 0) }
                let time = m.at(6, 3)?.double(11) ?? m.at(4, 2)?.double(11)
                add(Reference(url: file, kind: m.has(6) ? .video : m.has(4) ? .audio : m.has(5) ? .image : Kind(extension: file.pathExtension), pixels: size.flatMap { $0.width > 0 ? $0 : nil }, duration: time))
            }
            if let u = url(m) { add(Reference(url: u, kind: Kind(extension: u.pathExtension), pixels: nil, duration: nil)); return }
            for case .bytes(let d) in m.fields.map(\.value) where d.count > 8 && !d.starts(with: rtf) && d.range(of: marker) != nil { if let c = try? WireMessage(data: d) { walk(c) } }
        }
        walk(m)
        return order.compactMap { found[$0] }
    }
    public static func references(in p: ProPresentation) -> [Reference] { unique(p.cues.flatMap { references(in: $0.raw) } + references(in: rest(p))) }
    public static func references(in data: Data) throws -> [Reference] {
        guard data.range(of: marker) != nil else { _ = try WireMessage(data: data); return [] }
        return references(in: try WireMessage(data: data))
    }
    private static func rest(_ p: ProPresentation) -> WireMessage { WireMessage(p.raw.fields.filter { !(11...13).contains($0.number) }) }
    private static func unique(_ r: [Reference]) -> [Reference] { var seen: Set<URL> = []; return r.filter { seen.insert($0.url).inserted } }

    /// Points references elsewhere. Returns how many were changed.
    @discardableResult public static func replace(in m: inout WireMessage, _ target: (URL) -> URL?) -> Int {
        if let u = url(m) {
            guard let new = target(u), new != u else { return 0 }
            set(new, in: &m)
            return 1
        }
        var n = 0
        for i in m.fields.indices {
            guard case .bytes(let d) = m.fields[i].value, d.count > 8, !d.starts(with: rtf), d.range(of: marker) != nil, var c = try? WireMessage(data: d) else { continue }
            let k = replace(in: &c, target)
            if k > 0 { m.fields[i].value = .bytes(c.encoded()); n += k }
        }
        return n
    }
    @discardableResult public static func replace(in p: inout ProPresentation, _ target: (URL) -> URL?) -> Int {
        var n = 0
        for i in p.cues.indices { n += replace(in: &p.cues[i].raw, target) }
        for i in p.raw.fields.indices where !(11...13).contains(p.raw.fields[i].number) {
            var one = WireMessage([p.raw.fields[i]])
            let k = replace(in: &one, target)
            if k > 0 { p.raw.fields[i] = one.fields[0]; n += k }
        }
        return n
    }
    /// Writes a location the way ProPresenter does. The second, relative form is added only for folders where it was seen in real files.
    private static func set(_ u: URL, in m: inout WireMessage) {
        m.set(1, string: u.absoluteString); m.set(3, int: 1); m.set(4, nil); m.set(5, nil)
        let home = FileManager.default.homeDirectoryForCurrentUser.path + "/"
        for (root, folder) in [(3, "Documents/"), (4, "Downloads/")] where u.path.hasPrefix(home + folder) {
            m.edit([4]) { $0.set(1, int: root); $0.set(2, string: String(u.path.dropFirst((home + folder).count))) }
        }
    }
}

/// A file index for finding media by name, then checking its picture size or length.
public struct MediaSearch: Sendable {
    public struct Match: Hashable, Sendable, Identifiable {
        public enum Quality: Int, Comparable, Sendable { case similarName, sameName, confirmed
            public static func < (a: Self, b: Self) -> Bool { a.rawValue < b.rawValue }
            public var title: String { switch self { case .similarName: "Similar name"; case .sameName: "Same name"; case .confirmed: "Name and size match" } }
        }
        public var url: URL, quality: Quality, bytes: Int64
        public var id: URL { url }
    }
    private var names: [String: [URL]] = [:], stems: [String: [URL]] = [:]
    public private(set) var fileCount = 0
    public init() {}

    public static func key(_ s: String) -> String { s.precomposedStringWithCanonicalMapping.lowercased() }
    public mutating func add(folder: URL, isCancelled: () -> Bool = { false }) {
        guard let e = FileManager.default.enumerator(at: folder, includingPropertiesForKeys: [.isRegularFileKey], options: [.skipsHiddenFiles, .skipsPackageDescendants]) else { return }
        for case let u as URL in e {
            if isCancelled() { return }
            guard MediaLink.Kind(extension: u.pathExtension) != .other, (try? u.resourceValues(forKeys: [.isRegularFileKey]))?.isRegularFile == true else { continue }
            fileCount += 1
            names[Self.key(u.lastPathComponent), default: []].append(u)
            stems[Self.key(u.deletingPathExtension().lastPathComponent), default: []].append(u)
        }
    }
    /// Best matches first.
    public func matches(_ r: MediaLink.Reference) async -> [Match] {
        let same = names[Self.key(r.url.lastPathComponent)] ?? []
        let similar = (stems[Self.key(r.url.deletingPathExtension().lastPathComponent)] ?? []).filter { !same.contains($0) && MediaLink.Kind(extension: $0.pathExtension) == r.kind }
        var out: [Match] = []
        for (list, quality) in [(same, Match.Quality.sameName), (similar, .similarName)] {
            for u in list.prefix(40) {
                let bytes = Int64((try? u.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? 0)
                guard bytes > 0 else { continue }
                var q = quality
                if q == .sameName, await Self.agrees(u, r) { q = .confirmed }
                out.append(Match(url: u, quality: q, bytes: bytes))
            }
        }
        return out.sorted { ($0.quality, $0.bytes, $1.url.path) > ($1.quality, $1.bytes, $0.url.path) }
    }
    /// True only if the reference records a size or length and the file has the same.
    static func agrees(_ u: URL, _ r: MediaLink.Reference) async -> Bool {
        switch r.kind {
        case .image:
            guard let want = r.pixels, let has = pictureSize(u) else { return false }
            return (abs(has.width - want.width) < 1 && abs(has.height - want.height) < 1) || (abs(has.width - want.height) < 1 && abs(has.height - want.width) < 1)
        case .video, .audio:
            let asset = AVURLAsset(url: u)
            if let want = r.duration, want > 0, let d = try? await asset.load(.duration).seconds { return abs(d - want) < 0.5 }
            guard let want = r.pixels, let t = try? await asset.loadTracks(withMediaType: .video).first, let s = try? await t.load(.naturalSize) else { return false }
            return abs(s.width - want.width) < 1 && abs(s.height - want.height) < 1
        case .other: return false
        }
    }
    public static func pictureSize(_ u: URL) -> ProSize? {
        guard let s = CGImageSourceCreateWithURL(u as CFURL, nil), let p = CGImageSourceCopyPropertiesAtIndex(s, 0, nil) as? [CFString: Any],
              let w = p[kCGImagePropertyPixelWidth] as? Double, let h = p[kCGImagePropertyPixelHeight] as? Double, w > 0, h > 0 else { return nil }
        return (p[kCGImagePropertyOrientation] as? Int ?? 1) >= 5 ? ProSize(h, w) : ProSize(w, h)
    }
}
