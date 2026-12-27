import Foundation
import QuartzCore
import NDIBridge
@testable import Core
@testable import Screens

/// Receives NDI the way another computer would, on this Mac only: the tests must not show up in anybody's network.
final class Receiver: @unchecked Sendable {
    struct Picture { var width: Int, height: Int, format: Int32, rate: Double, bytes: [UInt8], at: Double
        /// Red, green, blue and alpha, 0…1.
        func colour(_ x: Double, _ y: Double) -> [Double] { let i = (min(height - 1, Int(y * Double(height))) * width + min(width - 1, Int(x * Double(width)))) * 4; return [2, 1, 0, 3].map { Double(bytes[i + $0]) / 255 } }
    }
    private let ndi: NDILibrary, me: UnsafeMutableRawPointer
    private let capture: NDIReceiveCapture, freeVideo: NDIReceiveFreeVideo, freeAudio: NDIReceiveFreeAudio, close: NDIReceiveDestroy

    static let isPossible: Bool = { stayHere(); return NDILibrary.isInstalled }()
    private static func stayHere() {
        let f = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-ndi-tests"); try? FileManager.default.createDirectory(at: f, withIntermediateDirectories: true)
        try? Data(#"{"ndi":{"adapters":{"allowed":["127.0.0.1"]},"networks":{"ips":"127.0.0.1","discovery":""}}}"#.utf8).write(to: f.appendingPathComponent("ndi-config.v1.json"))
        setenv("NDI_CONFIG_DIR", f.path, 1)
    }
    /// Names of the signals somebody looking for them finds.
    static func find(_ wanted: String, within seconds: Double = 6, group: String? = nil) async -> [String] {
        await Task.detached {
            guard let ndi = NDILibrary.shared, let make = ndi.function("find_create_v2", NDIFindCreate.self), let list = ndi.function("find_get_current_sources", NDIFindSources.self), let end = ndi.function("find_destroy", NDIFindDestroy.self) else { return [] }
            var s = NDIFinderSettings(showsLocal: true, groups: nil, addresses: nil)
            let f = (group ?? "").withCString { g -> UnsafeMutableRawPointer? in s.groups = group == nil ? nil : g; return make(&s) }
            guard let f else { return [] }
            defer { end(f) }
            let limit = CACurrentMediaTime() + seconds; var names: [String] = []
            while CACurrentMediaTime() < limit {
                var n: UInt32 = 0
                if let p = list(f, &n) { names = (0..<Int(n)).compactMap { p[$0].name.map { String(cString: $0) } } }
                if names.contains(where: { $0.contains(wanted) }) { break }
                usleep(20_000)
            }
            return names
        }.value
    }
    /// `color` 0: always blue, green, red, alpha.
    init?(_ source: String, color: Int32 = 0) {
        guard let n = NDILibrary.shared, let make = n.function("recv_create_v3", NDIReceiveCreate.self), let c = n.function("recv_capture_v3", NDIReceiveCapture.self), let v = n.function("recv_free_video_v2", NDIReceiveFreeVideo.self),
              let a = n.function("recv_free_audio_v3", NDIReceiveFreeAudio.self), let d = n.function("recv_destroy", NDIReceiveDestroy.self) else { return nil }
        let m = source.withCString { s -> UnsafeMutableRawPointer? in var r = NDIReceiverSettings(source: NDISource(name: s, address: nil), color: color, bandwidth: 100, allowsFields: false, name: nil); return make(&r) }
        guard let m else { return nil }
        ndi = n; me = m; capture = c; freeVideo = v; freeAudio = a; close = d
    }
    deinit { close(me) }
    /// The next picture, or nil.
    func picture(within ms: UInt32 = 3000, copies: Bool = true) async -> Picture? {
        await Task.detached { [self] in
            let end = CACurrentMediaTime() + Double(ms) / 1000
            while CACurrentMediaTime() < end {
                var v = NDIVideoFrame()
                guard capture(me, &v, nil, nil, 100) == 1, let p = v.data else { continue }
                defer { freeVideo(me, &v) }
                let w = Int(v.width), h = Int(v.height), s = Int(v.stride); var b: [UInt8] = []
                if copies { b.reserveCapacity(w * h * 4); for y in 0..<h { b.append(contentsOf: UnsafeBufferPointer(start: p + y * s, count: min(s, w * 4))) } }
                return Picture(width: w, height: h, format: v.format, rate: Double(v.rateN) / Double(v.rateD), bytes: b, at: CACurrentMediaTime())
            }
            return nil
        }.value
    }
    /// Sound of one channel that arrives within `seconds`.
    func sound(for seconds: Double) async -> (rate: Int, channels: Int, samples: [Float]) {
        await Task.detached { [self] in
            let end = CACurrentMediaTime() + seconds; var all: [Float] = [], rate = 0, channels = 0
            while CACurrentMediaTime() < end {
                var a = NDIAudioFrame()
                guard capture(me, nil, &a, nil, 50) == 2, let p = a.data else { continue }
                rate = Int(a.sampleRate); channels = Int(a.channels)
                p.withMemoryRebound(to: Float.self, capacity: Int(a.samples)) { all += UnsafeBufferPointer(start: $0, count: Int(a.samples)) }
                freeAudio(me, &a)
            }
            return (rate, channels, all)
        }.value
    }
}
