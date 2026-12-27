import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render

@MainActor @Suite struct AnnouncementsInCore {
    let c = temporaryContext()
    /// Three slides; the second brings a picture along.
    func open(_ name: String, announcement: Bool) throws -> PresentationDocument {
        let d = try c.documents.create(named: name, in: c.workspace.libraries[0]), picture = c.workspace.mediaURL.appendingPathComponent("p.png"); try Data([1]).write(to: picture)
        d.edit("Fill") { p in
            p.cues = ["a", "b", "c"].map { t in var q = ProCue.blank(size: ProSize(1920, 1080)); var s = q.slide!; s.elements = [box("", rtf(t))]; q.slide = s; return q }
            p.cues[1].actions.append(ProAction(media: MediaItem(name: "p", path: picture.path, kind: .image), size: ProSize(64, 36)))
            var g = ProGroup(name: "G", color: .white); g.cueIDs = p.cues.map(\.id); p.groups = [g]; p.isAnnouncement = announcement
        }
        try d.save(); return d
    }
    @Test func theLayerIsKeptInTheFileAndNothingElseChanges() throws {
        var p = ProPresentation(name: "N"); let before = p.encoded(); #expect(!p.isAnnouncement)
        p.isAnnouncement = true; #expect(p.raw.int(19) == 1); #expect(ProPresentation.isAnnouncement(p.encoded())); #expect(try ProPresentation(data: p.encoded()).isAnnouncement)
        p.isAnnouncement = false; #expect(p.encoded() == before); #expect(!ProPresentation.isAnnouncement(before)); #expect(!ProPresentation.isAnnouncement(Data([1, 2, 3])))
        // Written by another program as an explicit zero: not touched as long as nothing changes.
        p.raw.set(19, int: 0); let zero = p.encoded(); p.isAnnouncement = false; #expect(p.encoded() == zero)
    }
    @Test func aPresentationGoesToItsOwnLayer() throws {
        let song = try open("Song", announcement: false), news = try open("News", announcement: true), ids = news.content.cues.map(\.id)
        #expect(c.commands.show(cue: song.content.cues[1].id, in: song)); let background = c.live.media?.stamp; #expect(background != nil)
        #expect(c.commands.run(.slide(presentation: news.url.path, cue: ids[1])))
        #expect(c.live.announcement?.cueID == ids[1]); #expect(c.live.slide?.document == song.url)
        #expect(c.live.announcementMedia?.item.name == "p"); #expect(c.live.media?.stamp == background)
        // For once the other way round.
        #expect(c.commands.show(cue: ids[0], in: news, asAnnouncement: false)); #expect(c.live.slide?.document == news.url); #expect(c.live.announcement?.cueID == ids[1])
        #expect(c.live.isActive(.announcements)); c.commands.run(.clear(.announcements)); #expect(c.live.announcement == nil); #expect(c.live.announcementMedia == nil); #expect(!c.live.isActive(.announcements)); #expect(c.live.media != nil)
        c.commands.show(cue: ids[1], in: news); c.commands.run(.clearAll); #expect(c.live.announcement == nil); #expect(c.live.announcementMedia == nil); #expect(!c.commands.isAnnouncing)
    }
    @Test func eachLayerIsSteppedByItself() throws {
        let song = try open("Song", announcement: false), news = try open("News", announcement: true); var ends = 0; let bag = c.reachedEnd.sink { _ in ends += 1 }; defer { bag.cancel() }
        c.commands.show(cue: song.content.cues[0].id, in: song)
        for i in 0..<3 { #expect(c.commands.step(1, in: news, asAnnouncement: true)); #expect(c.live.announcement?.index == i) }
        #expect(!c.commands.step(1, in: news, asAnnouncement: true)); #expect(ends == 0); #expect(c.live.slide?.index == 0)
        c.commands.run(.nextSlide); #expect(c.live.slide?.index == 1); #expect(c.live.announcement?.index == 2)
        c.commands.step(-1, in: news, asAnnouncement: true); #expect(c.live.announcement?.index == 1)
        // With nothing on the main layer, “next” takes what is open, on its own layer.
        c.commands.run(.clearAll); c.documents.current = news; c.commands.run(.nextSlide); #expect(c.live.slide == nil); #expect(c.live.announcement?.index == 0)
    }
}

@MainActor @Suite struct MediaOnSlides {
    let c = temporaryContext()
    func action(_ k: MediaItem.Kind, _ f: (inout MediaItem) -> Void = { _ in }) -> ProAction { var i = MediaItem(name: "m", path: "/nowhere/m.x", kind: k); f(&i); return ProAction(media: i) }

    @Test func everyChoiceIsReadBackAsStored() throws {
        for kind in [MediaItem.Kind.video, .audio, .image] {
            for scale in MediaScaling.choices { for end in [nil] + MediaEnd.choices(kind, inList: false).map(Optional.some) {
                var a = action(kind) { $0.playback = .loop; $0.scaling = .stretch }, i = try #require(a.mediaItem); let was = i.scaling
                if kind != .audio { i.scaling = scale }; end?.apply(to: &i); a.writeMediaChoices(i)
                let b = try #require(ProAction(raw: WireMessage(data: a.raw.encoded())).mediaItem)
                #expect(b.scaling == (kind == .audio ? was : scale)); if let end { #expect(MediaEnd(b) == end) }
            } }
        }
        #expect(MediaEnd.choices(.image, inList: false).isEmpty); #expect(!MediaEnd.choices(.video, inList: false).contains(.next))
    }
    @Test func theRestOfTheMediaStays() throws {
        var a = action(.video) { $0.inPoint = 2; $0.outPoint = 9; $0.volume = 0.4 }; var m = a.media!; m.raw.edit([6, 1]) { $0.set(3, bool: true); $0.set(77, int: 5) }; m.raw.edit([6, 4]) { $0.set(5, bool: true); $0.set(6, double: 1.5) }; a.media = m
        let before = a.raw.encoded(); a.writeMediaChoices(try #require(a.mediaItem)); #expect(a.raw.encoded() == before, "nothing chosen, nothing written")
        var i = try #require(a.mediaItem); #expect(i.inPoint == 2 && i.outPoint == 9 && i.volume == 0.4); i.scaling = .stretch; MediaEnd.clear.apply(to: &i); a.writeMediaChoices(i)
        let r = a.media!.raw; #expect(r.at(6, 1)?.int(77) == 5 && r.at(6, 1)?.bool(3) == true && r.at(6, 4)?.double(6) == 1.5 && r.at(6, 3)?.double(2) == 2); #expect(r.at(6, 1)?.int(1) == 2 && r.at(6, 4)?.int(4) == 2)
        MediaEnd.hold.apply(to: &i); a.writeMediaChoices(i); #expect(a.media!.raw.at(6, 4)?.int(4) == nil)
    }
    @Test func aCountedLoopIsKept() throws {
        var a = action(.video); var m = a.media!; m.raw.edit([6, 3]) { $0.set(12, int: 2); $0.set(14, int: 4) }; a.media = m
        var i = try #require(a.mediaItem); #expect(i.settings.loopCount == 4 && i.playback == .loop); let before = a.raw.encoded(); a.writeMediaChoices(i); #expect(a.raw.encoded() == before)
        MediaEnd.loop.apply(to: &i); a.writeMediaChoices(i); #expect(a.mediaItem?.settings.loopCount == nil); #expect(a.media!.raw.at(6, 3)?.int(12) == 1)
    }
}
