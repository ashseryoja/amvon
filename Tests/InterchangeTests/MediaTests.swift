import AppKit
import Core
import ProFormat
import Testing
@testable import Interchange

@Suite struct References {
    @Test func everyPlaceIsFoundAndNothingElseChanges() throws {
        let a = URL(fileURLWithPath: "/Volumes/Old disk/Лес и река.png"), b = URL(fileURLWithPath: "/Volumes/Old disk/song.mp3"), new = URL(fileURLWithPath: "/tmp/New place/лес.png")
        var p = sample(media: a); let builder = DeckBuilder()
        p.cues[1].slide = builder.cue(elements: [builder.picture(a, pixels: ProSize(640, 360))]).slide
        var m = ProMedia(url: b, content: .audio); m.raw.set(901, string: "unknown"); p.cues[2].actions.append(.media(m))
        let before = try ProPresentation(data: p.encoded())
        let r = MediaLink.references(in: before)
        #expect(Set(r.map(\.url)) == [a, b]); #expect(r.first { $0.url == a }?.kind == .image); #expect(r.first { $0.url == b }?.kind == .audio)
        #expect(try Set(MediaLink.references(in: before.encoded()).map(\.url)) == [a, b])
        var after = before
        let changed = MediaLink.replace(in: &after) { $0 == a ? new : nil }; #expect(changed == 4) // each media stores its place twice
        let q = try ProPresentation(data: after.encoded())
        #expect(Set(MediaLink.references(in: q).map(\.url)) == [new, b]); #expect(q.raw.string(777) == "keep me"); #expect(texts(q) == texts(before))
        // And back again: apart from the relative form of the path, the file is the same.
        var back = q; MediaLink.replace(in: &back) { $0 == new ? a : nil }
        #expect(back.cues[2] == before.cues[2]); #expect(back.groups == before.groups)
        var same = before; #expect(MediaLink.replace(in: &same) { _ in nil } == 0); #expect(same.encoded() == before.encoded())
    }
    @Test func matchesAreRanked() async throws {
        let s = try Scratch(); try s.picture("a/photo.png", 640, 360); try s.picture("b/Photo.PNG", 100, 100); try s.write("c/photo.jpg", Scratch.png(5, 5)); try s.picture("c/other.png"); try s.write("c/photo.txt", "x")
        var m = MediaSearch(); m.add(folder: s.url); #expect(m.fileCount == 4)
        let r = await m.matches(.init(url: URL(fileURLWithPath: "/gone/photo.png"), kind: .image, pixels: ProSize(640, 360)))
        #expect(r.map(\.quality) == [.confirmed, .sameName, .similarName]); #expect(r[0].url.path.hasSuffix("a/photo.png"))
        #expect(await m.matches(.init(url: URL(fileURLWithPath: "/gone/none.png"), kind: .image)).isEmpty)
    }
}

@Suite @MainActor struct Relinking {
    private func setUp(_ s: Scratch) throws -> (AppContext, URL, URL) {
        let c = s.context(), ws = c.workspace, gone = URL(fileURLWithPath: "/Volumes/Gone/bg.png"), here = try s.picture("outside/lake.png", 320, 180)
        let one = try ws.add(sample("One", media: gone), to: "Songs"); try ws.add(sample("Two", media: here), to: "Songs"); try ws.add(sample("Three"), to: "Songs")
        var list = MediaPlaylist(name: "Loops", isAudio: false); list.items = [MediaItem(name: "bg", path: gone.path, kind: .image), MediaItem(name: "lake", path: here.path, kind: .image)]; ws.media.items = [list]
        ws.props.items = [PropSpec(name: "Logo", slide: DeckBuilder().cue(elements: [DeckBuilder().picture(gone, pixels: ProSize(64, 36))]).slide!.raw.encoded())]
        var m = MacroSpec(name: "Start"); m.commands = [.media(list.items[0])]; ws.macros.items = [m]
        return (c, one, here)
    }
    @Test func missingFilesAreFoundAndRelinked() async throws {
        let s = try Scratch(), (c, one, here) = try setUp(s), ws = c.workspace, old = try Data(contentsOf: one)
        let scan = MediaScan.run(.init(ws))
        #expect(scan.presentations == 3); #expect(scan.items.count == 2); #expect(scan.missing.map(\.name) == ["bg.png"])
        #expect(scan.missing[0].uses == [.presentation(one.resolvingSymlinksInPath()), .mediaList("Loops"), .prop("Logo"), .macro("Start")] || scan.missing[0].uses.count == 4)
        let file = try s.picture("archive/bg.png", 64, 36, .systemRed)
        var search = MediaSearch(); search.add(folder: s("archive"))
        let match = try #require(await search.matches(scan.missing[0].reference).first); #expect(match.quality == .confirmed)
        let r = await Relinker.apply([scan.missing[0].id: match.url], scan: scan, context: c)
        #expect(r.count(.failed) == 0, "\(r.text)")
        let after = MediaScan.run(.init(ws)); #expect(after.missing.isEmpty); #expect(Set(after.items.compactMap(\.found).map { $0.resolvingSymlinksInPath().path }) == [file.resolvingSymlinksInPath().path, here.resolvingSymlinksInPath().path])
        let kept = try FileManager.default.contentsOfDirectory(at: ws.backupsURL, includingPropertiesForKeys: nil).filter { $0.pathExtension == "pro" }
        #expect(kept.count == 1); #expect(try Data(contentsOf: kept[0]) == old)
    }
    @Test func mediaIsGathered() async throws {
        let s = try Scratch(), (c, _, here) = try setUp(s), ws = c.workspace
        let other = try s.picture("second/lake.png", 10, 10); try ws.add(sample("Four", media: other), to: "Songs")
        let r = await Relinker.gather(MediaScan.run(.init(ws)), context: c)
        #expect(r.count(.failed) == 0, "\(r.text)")
        #expect(try FileManager.default.contentsOfDirectory(atPath: ws.mediaURL.path).sorted() == ["lake 2.png", "lake.png"]) // same name, different pictures
        #expect(FileManager.default.fileExists(atPath: here.path))
        let scan = MediaScan.run(.init(ws)); let base = ws.mediaURL.resolvingSymlinksInPath().path
        #expect(scan.items.compactMap(\.found).allSatisfy { $0.resolvingSymlinksInPath().path.hasPrefix(base) }); #expect(scan.missing.count == 1)
        let again = await Relinker.gather(scan, context: c); #expect(again.lines.map(\.text) == ["All media is already in the workspace"])
    }
    @Test func openEditsSurvive() async throws {
        let s = try Scratch(), (c, one, _) = try setUp(s), d = try c.documents.document(one)
        d.edit("Rename") { $0.name = "Renamed" }
        let scan = MediaScan.run(.init(c.workspace)), file = try s.picture("archive/bg.png")
        _ = await Relinker.apply([scan.missing[0].id: file], scan: scan, context: c)
        let p = try ProPresentation(data: Data(contentsOf: one))
        #expect(p.name == "Renamed"); #expect(MediaLink.references(in: p).map(\.url) == [file]); #expect(c.documents.opened(one) === d)
    }
    @Test func copiesFollowThePolicy() throws {
        let s = try Scratch(), a = try s.write("a/x.txt", "new"), b = try s.write("b/x.txt", "old"), backups = s("backups")
        #expect(try SafeCopy.copy(a, to: s("b"), policy: .skip, backups: backups) == .kept(b)); #expect(try String(contentsOf: b, encoding: .utf8) == "old")
        #expect(try SafeCopy.copy(a, to: s("b"), policy: .keepBoth, backups: backups) == .copied(s("b/x 2.txt"))); #expect(try SafeCopy.copy(a, to: s("b"), policy: .keepBoth, backups: backups) == .identical(s("b/x 2.txt")))
        #expect(try SafeCopy.copy(a, to: s("b"), policy: .replace, backups: backups) == .replaced(b)); #expect(try String(contentsOf: b, encoding: .utf8) == "new")
        #expect(try FileManager.default.contentsOfDirectory(atPath: backups.path).count == 1)
    }
}
