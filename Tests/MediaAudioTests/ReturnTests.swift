import AppKit
import ProFormat
import Testing
import Core
import Render
@testable import MediaAudio

/// A video that clears itself gives the screen back to what was there before. One test at a time: other suites measure time meanwhile.
@Suite(.serialized) @MainActor struct Returning {
    let b = Bench()
    func once(_ n: String, _ seconds: Double, _ change: (inout MediaItem) -> Void = { _ in }) async throws -> MediaItem { let u = try await b.clip(n, seconds: seconds, picture: { _ in .blue }); return b.item(u) { MediaEnd.clear.apply(to: &$0); change(&$0) } }
    func loop(_ n: String = "loop.mov", _ seconds: Double = 4) async throws -> MediaItem { b.item(try await b.clip(n, seconds: seconds)) }
    func start(_ i: MediaItem) async -> MediaPlayback? { b.engine.play(i); #expect(await soon { b.engine.picture?.item.id == i.id && b.engine.picture?.phase == .playing }); return b.engine.picture }
    var now: String? { b.live.media?.item.name }

    @Test func theBackgroundGoesOnWhereItWas() async throws {
        let bg = try await loop(), clip = try await once("clip.mov", 1); b.bin([bg, clip])
        let first = await start(bg); await pause(0.4); #expect(b.engine.video.back == nil)
        _ = await start(clip); #expect(b.engine.video.back == "loop"); #expect(await soon { first?.phase == .paused }); let place = try #require(first?.position)
        #expect(await soon { now == "loop" }); #expect(b.engine.picture === first && b.live.media?.stamp == first?.stamp); #expect(await soon { first?.phase == .playing && b.engine.video.back == nil })
        let at = try #require(first?.position); #expect(at > place - 0.05 && at < place + 0.5, "at \(at), not at the beginning: it stopped at \(place)"); #expect((colour(first?.feed.shown)?.r ?? 0) > 0.7)
        #expect(b.engine.makeLayer(for: b.live.media!) != nil); #expect(await soon { first?.fadeLevel == 1 }); let p = first!.position; await pause(0.3); #expect(first!.position > p + 0.15, "it runs")
    }
    @Test func severalInARowComeBackToTheFirst() async throws {
        let bg = try await loop(), one = try await once("one.mov", 1.2), two = try await once("two.mov", 0.8); b.bin([bg, one, two])
        let first = await start(bg); _ = await start(one); _ = await start(one); _ = await start(two); #expect(b.engine.video.back == "loop")
        #expect(await soon { now == "loop" }); #expect(b.engine.picture === first); await pause(1.2); #expect(now == "loop")
    }
    @Test func clearingMeansClearing() async throws {
        let bg = try await loop(), clip = try await once("clip.mov", 0.6); b.bin([bg, clip])
        weak let first = await start(bg); _ = await start(clip); b.context.commands.run(.clear(.media)); #expect(b.live.media == nil && b.engine.video.back == nil)
        await pause(1); #expect(b.live.media == nil); #expect(await soon { first == nil }, "nothing stays loaded")
        _ = await start(clip); #expect(await soon { b.live.media == nil }, "with nothing before it the screen is empty")
    }
    @Test func theChoiceMayComeWhileItRuns() async throws {
        let bg = try await loop(), clip = try await once("clip.mov", 1.2) { MediaEnd.loop.apply(to: &$0) }; b.bin([bg, clip])
        _ = await start(bg); await pause(0.7); let place = try #require(b.engine.picture?.position); _ = await start(clip); #expect(b.engine.video.back == nil)
        b.library.change([clip.id]) { MediaEnd.clear.apply(to: &$0) }; #expect(b.engine.video.back == "loop")
        #expect(await soon { now == "loop" && b.engine.picture?.phase == .playing }); #expect(abs(try #require(b.engine.picture?.position) - place) < 0.5)
    }
    @Test func aPictureAndAPausedVideoComeBackAsTheyWere() async throws {
        let u = b.file("still.png"); Make.picture(u, .green); let still = b.item(u, .image), bg = try await loop(), clip = try await once("clip.mov", 0.5); b.bin([still, bg, clip])
        _ = await start(still); _ = await start(clip); #expect(await soon { now == "still" }); #expect(await soon { b.engine.picture?.phase == .playing }); #expect((colour(b.engine.picture?.feed.shown)?.g ?? 0) > 0.8)
        let p = await start(bg); b.engine.perform(.pause, on: .media); let place = p?.position; _ = await start(clip); #expect(await soon { now == "loop" }); await pause(0.3); #expect(p?.phase == .paused && p?.position == place)
    }
    @Test func aListThatRunsThroughComesBackToWhatWasBeforeIt() async throws {
        let bg = try await loop(), one = try await once("one.mov", 0.8) { MediaEnd.next.apply(to: &$0) }, two = try await once("two.mov", 0.8); b.bin([bg]); b.bin([one, two])
        _ = await start(bg); _ = await start(one); #expect(await soon { now == "two" }); #expect(await soon { now == "loop" }); await pause(1.2); #expect(now == "loop")
    }
    @Test func slidesMeanwhile() async throws {
        let bg = try await loop(), clip = try await once("clip.mov", 3) { $0.isForeground = true }; b.bin([bg, clip]); let c = b.context.commands
        let d = try b.context.documents.create(named: "Song", in: b.context.workspace.libraries[0])
        d.edit("Fill") { p in
            p.cues = [true, false].map { m in var q = ProCue.blank(size: ProSize(1920, 1080)); if m { q.actions.append(ProAction(media: bg, size: ProSize(64, 36))) }; return q }
            var g = ProGroup(name: "G", color: .white); g.cueIDs = p.cues.map(\.id); p.groups = [g]
        }
        for i in [1, 0] {
            c.show(cue: d.content.cues[0].id, in: d); #expect(await soon { b.engine.picture?.phase == .playing && now == "loop" }); let first = b.engine.picture, s = b.live.media?.stamp
            _ = await start(clip); #expect(b.live.slide == nil)
            c.show(cue: d.content.cues[i].id, in: d); #expect(b.live.slide?.index == i && b.live.media?.stamp == s && b.engine.picture === first, "words take over from the video, on their background, slide \(i)")
        }
    }
    @Test func announcementsHaveTheirOwn() async throws {
        let bg = try await loop(), u = b.file("news.png"); Make.picture(u, .green); let news = b.item(u, .image), clip = try await once("clip.mov", 0.6); b.bin([bg, news, clip]); let c = b.context.commands
        let main = await start(bg); c.announcing { b.engine.play(news) }; c.announcing { b.engine.play(clip) }; #expect(b.live.announcementMedia?.item.name == "clip" && b.engine.announcements.back == "news" && b.engine.video.back == nil)
        #expect(await soon { b.live.announcementMedia?.item.name == "news" }); #expect(b.engine.picture === main && main?.phase == .playing)
    }
    @Test func backAtOnce() async throws {
        let bg = try await loop(), clip = try await once("clip.mov", 4); b.bin([bg, clip]); let first = await start(bg); _ = await start(clip)
        #expect(b.engine.goBack(on: .media)); #expect(b.engine.picture === first && now == "loop"); await pause(0.8); #expect(first?.phase == .playing, "a pause that was planned no longer counts"); #expect(!b.engine.goBack(on: .media))
        b.engine.play(clip); await pause(0.05); #expect(b.engine.goBack(on: .media)); await pause(0.6); #expect(b.engine.picture === first && first?.phase == .playing)
    }
    /// The whole way, to the light on a screen: red background, blue video, red again and still moving through its frames, never empty in between.
    @Test func onTheScreen() async throws {
        let bg = try await loop(), clip = try await once("clip.mov", 1); b.bin([bg, clip])
        let size = CGSize(width: 192, height: 108), out = OutputCompositor(context: b.context, screenID: b.context.workspace.screens.items[0].id); out.resize(to: size, scale: 1)
        let frames = try #require(FrameRenderer(out.root, size: size))
        func seen() throws -> Make.Look { out.refresh(animated: true); return colour(try #require(frames.image(at: CACurrentMediaTime()))) }
        // Ten looks a second are enough, and leave the Mac to the tests that measure time.
        func until(_ ok: (Make.Look) -> Bool) async throws -> Bool { for _ in 0..<50 { if ok(try seen()) { return true }; await pause(0.1) }; return false }
        _ = await start(bg); #expect(try await until { $0.r > 0.7 }, "background"); _ = await start(clip); #expect(try await until { $0.b > 0.7 }, "video")
        var darkest = 1.0; #expect(try await until { darkest = min(darkest, max($0.r, $0.b)); return $0.r > 0.7 && $0.b < 0.2 }, "background again"); #expect(darkest > 0.3, "\(darkest)")
        #expect(now == "loop"); await pause(0.5); let c = try seen(); #expect(c.r > 0.7 && c.b < 0.2)
    }
}
