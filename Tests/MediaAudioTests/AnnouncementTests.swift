import AppKit
import ProFormat
import SwiftUI
import Testing
import Core
import Render
@testable import MediaAudio

/// Pictures and videos of the announcements run beside the background of the main slides.
@Suite @MainActor struct AnnouncementMedia {
    let b = Bench()
    /// A presentation whose slides bring these files; nil is a slide with nothing but words.
    func slides(_ name: String, _ media: [MediaItem?], announcement: Bool) throws -> PresentationDocument {
        let d = try b.context.documents.create(named: name, in: b.context.workspace.libraries[0])
        d.edit("Fill") { p in
            p.cues = media.map { m in var q = ProCue.blank(size: ProSize(1920, 1080)); if let m { q.actions.append(ProAction(media: m, size: ProSize(64, 36))) }; return q }
            var g = ProGroup(name: "G", color: .white); g.cueIDs = p.cues.map(\.id); p.groups = [g]; p.isAnnouncement = announcement
        }
        return d
    }
    func picture(_ n: String, foreground: Bool = true) -> MediaItem { let u = b.file(n); Make.picture(u, .green); return b.item(u, .image) { $0.isForeground = foreground } }

    @Test func theBackgroundGoesOnBelow() async throws {
        let u = try await b.clip(seconds: 2), loop = b.item(u); b.bin([loop])
        let song = try slides("Song", [loop], announcement: false), news = try slides("News", [picture("one.png"), picture("two.png"), nil], announcement: true), c = b.context.commands
        c.show(cue: song.content.cues[0].id, in: song); #expect(await soon { b.engine.picture?.phase == .playing }); let main = b.engine.picture?.stamp
        for i in 0..<2 {
            c.show(cue: news.content.cues[i].id, in: news); #expect(b.live.announcement?.index == i, "its own words stay with the picture"); #expect(b.live.announcementMedia?.item.name == ["one", "two"][i])
            #expect(await soon { (colour(b.engine.announced?.feed.shown)?.g ?? 0) > 0.8 })
            #expect(b.engine.makeLayer(for: b.live.announcementMedia!) != nil); #expect(b.engine.makeLayer(for: b.live.media!) != nil)
        }
        #expect(b.engine.picture?.stamp == main && b.engine.picture?.phase == .playing); #expect(b.live.slide != nil && b.live.media?.item.isForeground == false)
        #expect(await soon { b.engine.announcements.item?.name == "two" && b.engine.video.item?.path == u.path })
        c.show(cue: news.content.cues[2].id, in: news); #expect(b.live.announcementMedia == nil, "a slide of words follows the picture"); #expect(b.live.media?.stamp == main)
        c.show(cue: news.content.cues[0].id, in: news); c.run(.clear(.announcements)); #expect(b.engine.announced == nil); #expect(b.engine.picture?.stamp == main)
    }
    @Test func aVideoIsSteeredAndEndsByItself() async throws {
        let u = try await b.clip(seconds: 0.5), news = try slides("News", [b.item(u) { $0.isForeground = true }], announcement: true); b.bin([b.item(u) { $0.playback = .stop; $0.settings.clearsAtEnd = true }])
        b.context.commands.show(cue: news.content.cues[0].id, in: news)
        #expect(await soon { b.engine.announced?.phase == .playing }); #expect(b.live.media == nil); #expect(b.context.playback?.playback(.announcements)?.isPlaying == true); #expect(b.context.playback?.playback(.media) == nil)
        #expect(await soon { b.live.announcementMedia == nil }); #expect(b.live.announcement != nil)
    }
    @Test func theSameBackgroundDoesNotStartOver() async throws {
        let u = try await b.clip(seconds: 2), i = b.item(u); b.bin([i]); let news = try slides("News", [i, i], announcement: true), c = b.context.commands
        c.show(cue: news.content.cues[0].id, in: news); #expect(await soon { b.engine.announced?.phase == .playing }); let s = b.live.announcementMedia?.stamp
        c.show(cue: news.content.cues[1].id, in: news); #expect(b.live.announcementMedia?.stamp == s)
    }
}

/// What the menu of an item offers for its size and its end.
@Suite struct MediaChoices {
    @Test func everyEndIsReadBackAsChosen() {
        for kind in [MediaItem.Kind.video, .audio, .image] {
            let all = MediaEnd.choices(kind); #expect(Set(all.map { $0.title(MediaItem(name: "", path: "", kind: kind)) }).count == all.count)
            for a in all { for e in all { var i = MediaItem(name: "", path: "", kind: kind); a.apply(to: &i); e.apply(to: &i); #expect(MediaEnd(i) == e, "\(kind): \(a), then \(e)") } }
        }
        #expect(MediaEnd.choices(.input).isEmpty)
    }
    @Test func whatTheyMeanForThePlayer() {
        var i = MediaItem(name: "", path: "", kind: .video); i.settings.loopCount = 3
        MediaEnd.loop.apply(to: &i); #expect(i.playback == .loop && i.settings.loopCount == nil)
        MediaEnd.clear.apply(to: &i); #expect(i.playback == .stop && i.settings.clearsAtEnd)
        MediaEnd.hold.apply(to: &i); #expect(i.playback == .stop && !i.settings.clearsAtEnd)
        MediaEnd.next.apply(to: &i); #expect(i.playback == .next)
    }
    @Test @MainActor func aChoiceReachesWhatIsOnAir() async throws {
        let b = Bench(), u = try await b.clip(seconds: 0.6), i = b.item(u); b.bin([i]); b.engine.play(i); #expect(await soon { b.engine.picture?.phase == .playing }); let s = b.live.media?.stamp
        b.library.change([i.id]) { MediaEnd.hold.apply(to: &$0); $0.scaling = .stretch }
        #expect(await soon { b.live.media?.item.scaling == .stretch }); #expect(b.live.media?.stamp == s, "without starting over"); #expect(await soon { b.engine.picture?.phase == .ended }); #expect(b.live.media != nil)
    }
}

/// The menu of an item as AppKit would open it.
@Suite @MainActor struct MediaMenu {
    private func menu(_ i: MediaItem, in b: Bench) throws -> [String: NSMenuItem] {
        let view = NSHostingView(rootView: Color.black.frame(width: 100, height: 100).contentShape(.rect).contextMenu { ItemMenu(b.engine, i, [i.id], []) })
        let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 100, height: 100), styleMask: [.borderless], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.contentView = view; view.layoutSubtreeIfNeeded()
        let click = try #require(NSEvent.mouseEvent(with: .rightMouseDown, location: CGPoint(x: 50, y: 50), modifierFlags: [], timestamp: 0, windowNumber: w.windowNumber, context: nil, eventNumber: 0, clickCount: 1, pressure: 1))
        let m = try #require(view.hitTest(CGPoint(x: 50, y: 50))?.menu(for: click) ?? view.menu(for: click)); m.delegate?.menuNeedsUpdate?(m); m.update()
        return Dictionary(m.items.map { ($0.title, $0) }, uniquingKeysWith: { a, _ in a })
    }
    @Test func sizeAndPlaybackLieOpen() throws {
        let b = Bench(), i = b.item(b.file("v.mov")) { $0.scaling = .fill; $0.playback = .loop }; b.bin([i])
        let m = try menu(i, in: b)
        for t in ["Scale to fill", "Scale to fit", "Stretch to fill", "Loop endlessly", "Play once and hold", "Play once and clear"] { #expect(m[t] != nil, "\(t)") }
        #expect(m["Scale to fill"]?.state == .on && m["Loop endlessly"]?.state == .on && m["Stretch to fill"]?.state == .off)
        for t in ["Stretch to fill", "Play once and clear"] { let e = try #require(m[t]); #expect(NSApp.sendAction(try #require(e.action), to: e.target, from: e)) }
        let now = try #require(b.library.item(i.id)); #expect(now.scaling == .stretch && MediaEnd(now) == .clear)
    }
    @Test func aTrackWaitsOnlyForAnother() async throws {
        let b = Bench(); for n in ["a", "b"] { try Make.tone(b.file("\(n).wav"), seconds: 5, level: 0.1) }
        let a = ["a", "b"].map { b.item(b.file("\($0).wav"), .audio) }; b.bin(a, audio: true)
        #expect(try menu(a[1], in: b)["Play after this track"]?.isEnabled == false)
        b.engine.play(a[0]); #expect(await soon { b.engine.sound?.phase == .playing })
        let e = try #require(try menu(a[1], in: b)["Play after this track"]); #expect(e.isEnabled); NSApp.sendAction(try #require(e.action), to: e.target, from: e)
        #expect(b.engine.upNext == [a[1].id]); #expect(try menu(a[1], in: b)["Do not play next"] != nil)
    }
}
