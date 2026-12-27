import Foundation
import NDIBridge

/// The NDI library of its makers, opened the first time a signal is sent. Amvon does not contain it: it comes with the free NDI Tools.
final class NDILibrary: @unchecked Sendable {
    static let download = URL(string: "https://ndi.video/tools/")!, notice = "NDI® is a registered trademark of Vizrt NDI AB."
    /// Nil until it is needed, and when the Mac has none.
    static var shared: NDILibrary? { lock.withLock { if opened == nil { opened = find().flatMap(NDILibrary.init) }; return opened } }
    private static let lock = NSLock()
    nonisolated(unsafe) private static var opened: NDILibrary?

    /// Where the library lies on this Mac: its usual place, or inside one of NDI's own tools.
    static func find(_ files: FileManager = .default) -> URL? {
        let own = ["NDI_RUNTIME_DIR_V6", "NDI_RUNTIME_DIR_V5"].compactMap { ProcessInfo.processInfo.environment[$0] }.map { URL(fileURLWithPath: $0) }
        let usual = ["/usr/local/lib", "/opt/homebrew/lib", "/Library/NDI SDK for Apple/lib/macOS"].map { URL(fileURLWithPath: $0) }
        let programs = [URL(fileURLWithPath: "/Applications"), files.homeDirectoryForCurrentUser.appendingPathComponent("Applications")]
        let tools = programs.flatMap { p in ["NDI Scan Converter", "NDI Video Monitor", "NDI Test Patterns"].map { p.appendingPathComponent("\($0).app/Contents/Frameworks") } }
        return ([Bundle.main.privateFrameworksURL].compactMap { $0 } + own + usual + tools).map { $0.appendingPathComponent("libndi.dylib") }.first { files.fileExists(atPath: $0.path) }
    }
    static var isInstalled: Bool { find() != nil }

    let url: URL, version: String
    let create: NDISendCreate, destroy: NDISendDestroy, video: NDISendVideo, audio: NDISendAudio, connections: NDISendConnections, source: NDISendSource
    private let handle: UnsafeMutableRawPointer

    init?(_ u: URL) {
        guard let h = dlopen(u.path, RTLD_NOW | RTLD_LOCAL) else { return nil }
        func f<T>(_ n: String, _ t: T.Type) -> T? { dlsym(h, "NDIlib_" + n).map { unsafeBitCast($0, to: T.self) } }
        guard let start = f("initialize", NDIInitialize.self), let c = f("send_create", NDISendCreate.self), let d = f("send_destroy", NDISendDestroy.self),
              let v = f("send_send_video_async_v2", NDISendVideo.self), let a = f("send_send_audio_v3", NDISendAudio.self), let n = f("send_get_no_connections", NDISendConnections.self), let s = f("send_get_source_name", NDISendSource.self),
              start() else { dlclose(h); return nil }
        url = u; handle = h; create = c; destroy = d; video = v; audio = a; connections = n; source = s
        version = f("version", NDIVersion.self).flatMap { $0() }.map { String(cString: $0) } ?? ""
    }
    func function<T>(_ n: String, _ t: T.Type) -> T? { dlsym(handle, "NDIlib_" + n).map { unsafeBitCast($0, to: T.self) } }
}
