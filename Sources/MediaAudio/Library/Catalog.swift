import AppKit
import AVFoundation
import CryptoKit
import Core
import Render

enum StillImages { static func load(_ u: URL) -> CGImage? { ImageCache.shared.image(u) } }

/// What is known about the files in the bins: length, size, problems and thumbnails. Everything is read in the background.
@MainActor final class MediaCatalog: ObservableObject {
    enum Problem: Equatable { case missing, damaged, noAccess
        var short: String { switch self { case .missing: "Missing"; case .damaged: "Cannot be played"; case .noAccess: "No permission" } }
        var text: String { switch self { case .missing: "The file is missing"; case .damaged: "The file cannot be played"
            case .noAccess: "Amvon may not read this folder. Allow it in System Settings, Privacy & Security, Files & Folders" } }
    }
    struct Info: Equatable, Sendable { var duration: Double?; var size: CGSize?; var problem: Problem? }
    @Published private(set) var info: [String: Info] = [:]
    private let context: AppContext, cache = NSCache<NSString, CGImage>(), folder: URL
    private var asked: Set<String> = []
    private static let gate = Gate(3)

    init(_ c: AppContext, cacheFolder: URL? = nil) {
        context = c; cache.countLimit = 600
        folder = cacheFolder ?? FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("Amvon/Thumbnails")
    }
    func url(_ i: MediaItem) -> URL? { i.kind == .input ? nil : context.resolve(URL(fileURLWithPath: i.path)) }
    func isMissing(_ i: MediaItem) -> Bool { i.kind != .input && info[i.path]?.problem == .missing }
    /// Reads a file's details once.
    func want(_ i: MediaItem) {
        guard i.kind != .input, asked.insert(i.path).inserted else { return }
        Task { info[i.path] = await read(i) }
    }
    func read(_ i: MediaItem) async -> Info {
        guard let u = url(i) else { return Info(problem: .missing) }
        await Self.gate.enter(); defer { Self.gate.leave() }
        // macOS asks the person once per folder and holds the reader until they answer, so this never happens on the main thread.
        if await Task.detached(operation: { Self.isForbidden(u) }).value { return Info(problem: .noAccess) }
        switch i.kind {
        case .input: return Info()
        case .image:
            return await Task.detached { () -> Info in
                guard let s = CGImageSourceCreateWithURL(u as CFURL, nil), let p = CGImageSourceCopyPropertiesAtIndex(s, 0, nil) as? [CFString: Any], let w = p[kCGImagePropertyPixelWidth] as? Double, let h = p[kCGImagePropertyPixelHeight] as? Double else { return Info(problem: .damaged) }
                let turned = (p[kCGImagePropertyOrientation] as? Int ?? 1) > 4
                return Info(size: turned ? CGSize(width: h, height: w) : CGSize(width: w, height: h))
            }.value
        case .video, .audio:
            guard let f = try? await MediaFile.open(u, wantsVideo: i.kind == .video) else { return Info(problem: .damaged) }
            let s = f.video.map { [.left, .right].contains($0.orientation) ? CGSize(width: $0.size.height, height: $0.size.width) : $0.size }
            return Info(duration: f.duration, size: s)
        }
    }
    /// The file is there, but this app was not allowed into its folder.
    nonisolated static func isForbidden(_ u: URL) -> Bool { let f = Darwin.open(u.path, O_RDONLY); if f >= 0 { close(f); return false }; return errno == EPERM || errno == EACCES }
    /// Files may come and go while the app is in the background.
    func refresh(_ items: [MediaItem]) {
        for i in items where i.kind != .input {
            let missing = url(i) == nil
            if (info[i.path]?.problem == .missing) != missing || info[i.path]?.problem == .noAccess || info[i.path] == nil { asked.remove(i.path); want(i) }
        }
    }
    func thumbnail(_ i: MediaItem) async -> CGImage? {
        guard i.kind == .image || i.kind == .video, let u = url(i) else { return nil }
        let a = await Task.detached { () -> (changed: Double, size: Int64) in var s = stat(); return stat(u.path, &s) == 0 ? (Double(s.st_mtimespec.tv_sec), s.st_size) : (0, 0) }.value
        let time = i.inPoint, name = "\(u.path)|\(a.changed)|\(a.size)|\(time)"
        let key = SHA256.hash(data: Data(name.utf8)).prefix(16).map { String(format: "%02x", $0) }.joined()
        if let hit = cache.object(forKey: key as NSString) { return hit }
        await Self.gate.enter(first: true); defer { Self.gate.leave() }
        if Task.isCancelled { return nil }
        let file = folder.appendingPathComponent(key + ".png"), video = i.kind == .video
        let img: CGImage? = await Task.detached(priority: .utility) { () -> CGImage? in
            func small(_ u: URL) -> CGImage? {
                CGImageSourceCreateWithURL(u as CFURL, nil).flatMap { CGImageSourceCreateThumbnailAtIndex($0, 0, [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceCreateThumbnailWithTransform: true, kCGImageSourceThumbnailMaxPixelSize: 480] as CFDictionary) }
            }
            if let hit = small(file) { return hit }
            var made: CGImage?
            if video {
                let asset = AVURLAsset(url: u), g = AVAssetImageGenerator(asset: asset)
                g.appliesPreferredTrackTransform = true; g.maximumSize = CGSize(width: 480, height: 480)
                let length = (try? await asset.load(.duration).seconds) ?? 0
                // The first frame is often black; look a little further in.
                made = try? await g.image(at: CMTime(min(time + min(1, length * 0.1), max(0, length - 0.05)))).image
            } else { made = small(u) }
            if let made {
                try? FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
                if let d = CGImageDestinationCreateWithURL(file as CFURL, "public.png" as CFString, 1, nil) { CGImageDestinationAddImage(d, made, nil); CGImageDestinationFinalize(d) }
            }
            return made
        }.value
        if let img { cache.setObject(img, forKey: key as NSString) }
        return img
    }
    /// Lets only a few files be read at a time, so opening a large bin does not disturb playback. Thumbnails in view go before details of files further down.
    @MainActor final class Gate {
        private var free: Int, waiting: [CheckedContinuation<Void, Never>] = []
        init(_ n: Int) { free = n }
        func enter(first: Bool = false) async { if free > 0 { free -= 1 } else { await withCheckedContinuation { waiting.insert($0, at: first ? 0 : waiting.count) } } }
        func leave() { if waiting.isEmpty { free += 1 } else { waiting.removeFirst().resume() } }
    }
}
