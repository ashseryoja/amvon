import AppKit
import AVFoundation
import ProFormat
import UniformTypeIdentifiers

public struct MediaRules: Codable, Equatable, Sendable {
    /// Off: everything points to files where they are. On: added files are copied into the workspace and used from there.
    public var copiesFiles = false
    public init() {}
}

/// Media stays where it is, as in ProPresenter: slides, playlists, props and masks keep a link and play the file from its own place.
public extension Workspace {
    var copiesMedia: Bool {
        get { mediaRules.items.first?.copiesFiles ?? false }
        set { var r = mediaRules.items.first ?? MediaRules(); r.copiesFiles = newValue; mediaRules.items = [r] }
    }
    /// macOS removes such files by itself, for example a screenshot dragged from the corner of the screen. A link to one would soon break.
    nonisolated static func isPassing(_ url: URL) -> Bool { url.pathComponents.contains("TemporaryItems") }
    /// The place to link an added file from: its own, or a copy in the workspace if that is what the user chose. `passing`: the file is about to disappear.
    func home(for url: URL, passing: Bool = false) throws -> URL {
        copiesMedia || passing || Self.isPassing(url) ? try Self.copy(url, into: mediaURL) : url.standardizedFileURL
    }
    /// Copies a file next to the others of the workspace, or finds the same file there. On the same disk macOS shares the space with the original.
    nonisolated static func copy(_ url: URL, into folder: URL) throws -> URL {
        let fm = FileManager.default, url = url.standardizedFileURL
        if url.path.hasPrefix(folder.standardizedFileURL.path + "/") { return url }
        try fm.createDirectory(at: folder, withIntermediateDirectories: true)
        let base = url.deletingPathExtension().lastPathComponent
        var to = folder.appendingPathComponent(url.lastPathComponent), n = 2
        while fm.fileExists(atPath: to.path) {
            if fm.contentsEqual(atPath: to.path, andPath: url.path) { return to }
            to = folder.appendingPathComponent("\(base) \(n)").appendingPathExtension(url.pathExtension); n += 1
        }
        try fm.copyItem(at: url, to: to)
        return to
    }
}

public extension MediaItem.Kind {
    /// What a file is, by what macOS knows of it. Nil: neither picture, video nor sound.
    static func of(_ url: URL) -> MediaItem.Kind? {
        guard let t = (try? url.resourceValues(forKeys: [.contentTypeKey]).contentType) ?? UTType(filenameExtension: url.pathExtension) else { return nil }
        return t.conforms(to: .image) || t.conforms(to: .pdf) ? .image : t.conforms(to: .audio) ? .audio : t.conforms(to: .audiovisualContent) ? .video : nil
    }
    /// What a dialog for opening files offers for this kind.
    var types: [UTType] { switch self { case .image: [.image, .pdf]; case .video: [.movie, .video, .audiovisualContent]; case .audio: [.audio]; case .input: [] } }
}
public extension MediaItem {
    /// A file as it is taken into a list or a slide. Sound plays once, pictures and videos stay.
    init?(file: URL) {
        guard let k = Kind.of(file) else { return nil }
        self.init(name: file.deletingPathExtension().lastPathComponent, path: file.path, kind: k); if k == .audio { playback = .stop }
    }
    /// Asks for files of these kinds. Empty when the user changes their mind.
    @MainActor static func choose(_ kinds: [Kind], many: Bool = false, folders: Bool = false, prompt: String = "Add", message: String = "") -> [URL] {
        let p = NSOpenPanel(); p.allowedContentTypes = kinds.flatMap(\.types); p.allowsMultipleSelection = many; p.canChooseDirectories = folders; p.prompt = prompt; p.message = message
        return p.runModal() == .OK ? p.urls : []
    }
}
public extension ProSize {
    /// The size of a picture, or of the first frame of a video, already turned the right way.
    init?(of url: URL, _ kind: MediaItem.Kind) {
        switch kind {
        case .image:
            guard let s = CGImageSourceCreateWithURL(url as CFURL, nil), let p = CGImageSourceCopyPropertiesAtIndex(s, 0, nil) as? [CFString: Any],
                  let w = p[kCGImagePropertyPixelWidth] as? Double, let h = p[kCGImagePropertyPixelHeight] as? Double, w > 0, h > 0 else { return nil }
            self = (p[kCGImagePropertyOrientation] as? Int ?? 1) > 4 ? ProSize(h, w) : ProSize(w, h)
        case .video:
            let g = AVAssetImageGenerator(asset: AVURLAsset(url: url)); g.appliesPreferredTrackTransform = true
            guard let i = try? g.copyCGImage(at: .zero, actualTime: nil) else { return nil }
            self.init(Double(i.width), Double(i.height))
        case .audio, .input: return nil
        }
    }
}
