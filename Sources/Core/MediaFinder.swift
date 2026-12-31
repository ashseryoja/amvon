import Foundation
import ProFormat

/// Finds the file behind a media reference: its stored path first, then the media folder of the workspace by name. Works on any thread.
public struct MediaFinder: Hashable, Sendable {
    public let folder: URL?
    /// Without a folder only stored paths count.
    public init(folder: URL? = nil) { self.folder = folder }
    public func callAsFunction(_ url: URL?) -> URL? {
        guard let url else { return nil }
        if !url.isFileURL || FileManager.default.fileExists(atPath: url.path) { return url }
        guard let local = folder?.appendingPathComponent(url.lastPathComponent), FileManager.default.fileExists(atPath: local.path) else { return nil }
        return local
    }
}

/// Tells whether a file is still the one it was. Another one under the same name has another number, date or size.
public struct FileStamp: Hashable, Sendable {
    let number: UInt64, size: Int64, seconds: Int, nanoseconds: Int
    public init?(_ url: URL) {
        var s = stat()
        guard url.isFileURL, stat(url.path, &s) == 0 else { return nil }
        number = s.st_ino; size = s.st_size; seconds = s.st_mtimespec.tv_sec; nanoseconds = s.st_mtimespec.tv_nsec
    }
}

public extension ProMedia {
    /// Seconds into a video where it begins, when its start is cut off.
    var start: Double { content == .video ? max(0, raw.at(6, 3)?.double(2) ?? 0) : 0 }
}
