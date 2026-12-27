import Foundation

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
