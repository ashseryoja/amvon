import Foundation
import Testing
import Core
@testable import MediaAudio

/// Runs only when AMVON_LIBRARY names a copy of a real workspace. Plays its videos silently from where they are and prints counts, never names.
@MainActor @Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_LIBRARY"] != nil), .serialized) struct RealLibrary {
    @Test func thumbnailsInViewComeFirst() async throws {
        let b = Bench(workspace: URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_LIBRARY"]!)), c = b.engine.catalog, t = hostNow()
        let all = b.context.workspace.media.items.flatMap(\.items), seen = all.filter { $0.kind == .video && FileManager.default.fileExists(atPath: $0.path) }.prefix(12)
        #expect(await soon { !c.info.isEmpty })
        await withTaskGroup(of: Void.self) { g in for i in seen { g.addTask { @MainActor in #expect(await c.thumbnail(i) != nil) } } }
        let shown = hostNow() - t, read = c.info.count
        #expect(await soon(60) { c.info.count == Set(all.filter { $0.kind != .input }.map(\.path)).count })
        print("REAL 12 thumbnails after \(shown) s with \(read) files read; all details after \(hostNow() - t) s"); #expect(shown < 5)
    }
    @Test func videosPlayFromTheirOwnPlace() async throws {
        let b = Bench(workspace: URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_LIBRARY"]!)), all = b.context.workspace.media.items.flatMap(\.items)
        let there = all.filter { $0.kind == .video && FileManager.default.fileExists(atPath: $0.path) }, step = max(1, there.count / 24)
        var starts: [Double] = [], n = 0
        for i in stride(from: 0, to: there.count, by: step).map({ there[$0] }) {
            let t = hostNow(); b.engine.play(i)
            guard await soon(8, { b.live.media?.item.path == i.path && b.engine.picture?.item.path == i.path && b.engine.picture?.phase == .playing && b.engine.picture?.feed.shown != nil }) else { Issue.record("video \(n) did not start"); n += 1; continue }
            starts.append(hostNow() - t); let from = b.engine.picture?.position ?? 0
            #expect(await soon { (b.engine.picture?.position ?? 0) > from + 0.3 }, "video \(n) stands still"); n += 1
        }
        print("REAL played \(starts.count) of \(n), \(all.count) items; start \(starts.sorted()[starts.count / 2]) s, slowest \(starts.max() ?? 0) s")
        let gone = try #require(all.first { $0.kind == .video && !FileManager.default.fileExists(atPath: $0.path) }), now = b.live.media
        b.engine.play(gone); #expect(b.live.media == now, "a missing file leaves the picture on screen")
        let lost = all.filter { !FileManager.default.fileExists(atPath: $0.path) }.count
        #expect(await soon(30) { all.filter(b.engine.catalog.isMissing).count == lost }); print("REAL missing", lost)
        #expect(try FileManager.default.contentsOfDirectory(atPath: b.context.workspace.mediaURL.path).isEmpty, "nothing was copied")
    }
}
