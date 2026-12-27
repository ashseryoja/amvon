import Testing
import Foundation
import Core
@testable import MediaAudio

@Suite struct ModelTests {
    @Test @MainActor func timesAddUp() {
        let whole = { (t: String) in t.split(separator: ":").reduce(0) { $0 * 60 + Int($1)! } }
        for at in stride(from: 0.0, through: 20, by: 0.13) { #expect(whole(elapsedText(at)) + whole(clockText(20 - at)) == 20, "at \(at)") }
        // A length that is not whole can come out one second short, never longer than the length shown.
        for at in stride(from: 0.0, through: 6.9, by: 0.13) { #expect([6, 7].contains(whole(elapsedText(at)) + whole(clockText(6.9 - at))), "at \(at)") }
        var i = MediaItem(name: "a", path: "/a.mov", kind: .video); #expect(i.playingTime(of: 8) == 8)
        i.inPoint = 0.5; i.outPoint = 7.4; #expect(abs(i.playingTime(of: 8) - 6.9) < 1e-9); i.outPoint = 20; #expect(i.playingTime(of: 8) == 7.5)
    }
    @Test func oldFilesStillLoad() throws {
        // Written before `options`, `folder`, `shuffles` and `repeats` existed.
        let old = #"[{"id":"0B8E7E0C-6B0A-4C67-9D3C-1F2A3B4C5D6E","isAudio":false,"name":"Loops","items":[{"id":"1B8E7E0C-6B0A-4C67-9D3C-1F2A3B4C5D6E","name":"Sea","path":"/x/sea.mov","kind":"video","scaling":"fit","playback":"next","inPoint":1.5,"volume":0.5,"isForeground":true,"markers":[2,4]}]}]"#
        let p = try JSONDecoder().decode([MediaPlaylist].self, from: Data(old.utf8))[0], i = p.items[0]
        #expect(i.scaling == .fit && i.playback == .next && i.inPoint == 1.5 && i.isForeground && i.options == nil && p.folder == nil && p.shuffles == nil)
        #expect(i.settings.markers.map(\.time) == [2, 4])
        #expect(i.settings.markers.map(\.id) == i.settings.markers.map(\.id), "identifiers of bare markers stay the same")
    }
    @Test func optionsSurviveSavingAndMissingFields() throws {
        var i = MediaItem(name: "a", path: "/a.mov", kind: .video)
        i.settings.effects.sepia = 0.4; i.settings.softLoop = 1.5; i.settings.markers = [MediaMarker(time: 3, name: "Turn", command: .clearAll)]
        #expect(i.markers == [3])
        #expect(try JSONDecoder().decode(MediaItem.self, from: JSONEncoder().encode(i)) == i)
        // A file from a version with fewer fields.
        let part = try JSONDecoder().decode(MediaOptions.self, from: Data(#"{"softLoop":2,"effects":{"blur":0.3}}"#.utf8))
        #expect(part.softLoop == 2 && part.effects.blur == 0.3 && part.effects.contrast == 1 && part.markers.isEmpty)
        i.settings = MediaOptions()
        #expect(i.options == nil, "defaults store nothing")
    }
    @Test func settingsFillInWhatIsMissing() throws {
        let s = try JSONDecoder().decode(MediaSettings.self, from: Data(#"{"masterVolume":0.4,"recording":{"codec":"hevc"}}"#.utf8))
        #expect(s.masterVolume == 0.4 && s.crossfade == 2 && s.recording.codec == .hevc && s.recording.frameRate == 30)
    }
    @Test @MainActor func timesCanBeTyped() {
        #expect(TimeField.parse("1:02.5") == 62.5); #expect(TimeField.parse("90") == 90); #expect(TimeField.parse("1:00:01") == 3601); #expect(TimeField.parse("0,5") == 0.5)
        #expect(TimeField.parse("abc") == nil); #expect(TimeField.parse("-3") == nil); #expect(TimeField.parse("") == nil)
        #expect(TimeField.format(62.5) == "1:02.50")
    }
    @Test func recordingSizeFollowsTheScreen() {
        var s = RecordingSettings()
        #expect(s.size(of: .init(1920, 1080)) == CGSize(width: 1920, height: 1080))
        s.height = 720
        #expect(s.size(of: .init(3840, 1080)) == CGSize(width: 2560, height: 720))
        #expect(s.size(of: .init(1023, 767)).width.truncatingRemainder(dividingBy: 2) == 0, "encoders need even sizes")
        s.codec = .proRes; s.container = .mp4
        #expect(s.fileContainer == .mov)
    }
    @Test func busPlacesAndMixesByTime() {
        let b = AudioBus()
        b.add([1, 1], at: 0); #expect(b.read(upTo: 4).samples.count == 8, "reading works without sources")
        b.begin(at: 100)
        b.add([0.25, 0.25, 0.25, 0.25], at: 2); b.add([0.5, 0.5], at: 3); b.add([0.9, 0.9], at: 3)
        let r = b.read(upTo: 5)
        #expect(r.start == 0 && r.samples == [0, 0, 0, 0, 0.25, 0.25, 1, 1, 0, 0], "sums, and never beyond full level")
        b.add([1, 1, 0.5, 0.5], at: 4)
        #expect(b.read(upTo: 6).samples == [0.5, 0.5], "what comes too late is left out")
        #expect(b.index(at: 100.5) == 24000)
    }
}

@Suite @MainActor struct LibraryTests {
    private func items(_ n: Int, _ k: MediaItem.Kind = .audio, in b: Bench) -> [MediaItem] { (0..<n).map { i in let u = b.file("\(i).wav"); FileManager.default.createFile(atPath: u.path, contents: Data([UInt8(i)])); return b.item(u, k) } }

    @Test func movingKeepsOrder() {
        let b = Bench(), a = items(5, .video, in: b), p = b.bin(a), names = { b.library.all[0].items.map { a.firstIndex(of: $0)! } }
        b.library.move([a[3].id, a[4].id], to: p, before: a[1].id); #expect(names() == [0, 3, 4, 1, 2])
        b.library.move([a[0].id], to: p); #expect(names() == [3, 4, 1, 2, 0])
        b.library.move([a[3].id, a[4].id], to: p, before: a[4].id); #expect(names() == [3, 4, 1, 2, 0], "dropping on itself changes nothing")
        let q = b.library.addPlaylist("Second", audio: false)
        b.library.move([a[1].id], to: q); #expect(b.library.playlist(of: a[1].id)?.id == q && names() == [3, 4, 2, 0])
        let sounds = b.library.addPlaylist("Sounds", audio: true)
        b.library.move([a[2].id], to: sounds); #expect(names() == [3, 4, 2, 0], "videos stay out of audio playlists")
    }
    @Test func nextFollowsOrderRepeatAndMissing() async {
        let b = Bench(); var a = items(4, in: b); a[1].path = "/nowhere/x.wav"
        let p = b.bin(a, audio: true)
        b.engine.catalog.refresh(a); #expect(await soon { b.engine.catalog.isMissing(a[1]) })
        #expect(b.library.next(after: a[0].id)?.id == a[2].id, "a missing track is passed over")
        #expect(b.library.next(after: a[3].id) == nil)
        b.library.change(playlist: p) { $0.repeats = true }
        #expect(b.library.next(after: a[3].id)?.id == a[0].id); #expect(b.library.next(after: a[0].id, step: -1)?.id == a[3].id)
    }
    @Test func shufflePlaysEverythingOnce() {
        let b = Bench(), a = items(8, in: b), p = b.bin(a, audio: true)
        b.library.change(playlist: p) { $0.shuffles = true }
        var seen = [a[0].id], now = a[0].id
        while let n = b.library.next(after: now), seen.count < 20 { seen.append(n.id); now = n.id }
        #expect(seen.count == 8 && Set(seen).count == 8)
        b.library.change(playlist: p) { $0.repeats = true }
        for _ in 0..<20 { let n = b.library.next(after: now); #expect(n != nil && n?.id != now); now = n!.id }
    }
    @Test func slidesUseTheBinsSettings() {
        let b = Bench(); var i = items(1, .video, in: b)[0]; i.settings.effects.sepia = 1; i.playback = .next
        b.bin([i])
        #expect(b.library.resolved(MediaItem(name: "x", path: i.path, kind: .video)) == i)
        var old = i; old.settings = MediaOptions(); old.isForeground = true
        let r = b.library.resolved(old); #expect(r.settings.effects.sepia == 1 && r.isForeground)
        #expect(b.library.resolved(MediaItem(name: "ding", path: "/x/ding.wav", kind: .audio)).playback == .stop, "a sound that belongs to a slide plays once")
    }
    @Test func addedFilesStayWhereTheyAre() async throws {
        let b = Bench(), u = b.file("from/loop.png"); try FileManager.default.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true); Make.picture(u, .red)
        #expect(!b.context.workspace.copiesMedia, "links are the rule until the user asks for copies")
        await b.library.add([u], to: nil)
        let i = try #require(b.library.all.flatMap(\.items).first { $0.name == "loop" })
        #expect(i.path == u.path); #expect(try FileManager.default.contentsOfDirectory(atPath: b.context.workspace.mediaURL.path).isEmpty)
    }
    @Test func missingFilesAreCountedWithoutBeingSeen() async throws {
        let b = Bench(), u = b.file("here.png"); Make.picture(u, .red)
        b.bin([b.item(u, .image)] + (0..<40).map { b.item(b.file("gone \($0).mp4")) })
        #expect(await soon { b.context.workspace.media.items.flatMap(\.items).filter(b.engine.catalog.isMissing).count == 40 })
    }
    @Test func importSortsCopiesAndSkips() async throws {
        let b = Bench(); b.context.workspace.copiesMedia = true
        let from = b.file("from"), sub = from.appendingPathComponent("sub"); try FileManager.default.createDirectory(at: sub, withIntermediateDirectories: true)
        Make.picture(from.appendingPathComponent("a.png"), .red); Make.picture(sub.appendingPathComponent("a.png"), .blue); try Make.tone(from.appendingPathComponent("t.wav"), seconds: 0.2)
        try Data("hello".utf8).write(to: from.appendingPathComponent("notes.txt"))
        let bin = b.library.addPlaylist("Backs", audio: false)
        let r = await b.library.add([from, from.appendingPathComponent("notes.txt")], to: bin)
        #expect(r.added.count == 3 && r.skipped == ["notes.txt"] && r.elsewhere == 1)
        let p = b.library.all.first { $0.id == bin }!, stored = p.items.map { URL(fileURLWithPath: $0.path).lastPathComponent }
        #expect(stored == ["a.png", "a 2.png"], "same name, different picture"); #expect(p.items.allSatisfy { $0.path.hasPrefix(b.context.workspace.mediaURL.path) })
        #expect(b.library.playlists(audio: true).first?.items.map(\.name) == ["t"]); #expect(b.library.playlists(audio: true).first?.items.first?.playback == .next)
        await b.library.add([from.appendingPathComponent("a.png")], to: bin)
        #expect(try FileManager.default.contentsOfDirectory(atPath: b.context.workspace.mediaURL.path).count == 3, "the same file is not copied twice")
    }
    @Test func relinkFindsMissingFiles() async throws {
        let b = Bench(), place = b.file("moved/deep"); try FileManager.default.createDirectory(at: place, withIntermediateDirectories: true)
        Make.picture(place.appendingPathComponent("Sea.PNG"), .blue); Make.picture(place.appendingPathComponent("sky.jpg"), .blue); try Make.tone(place.appendingPathComponent("song.wav"), seconds: 0.1)
        let a = [b.item(URL(fileURLWithPath: "/old/sea.png"), .image), b.item(URL(fileURLWithPath: "/old/sky.png"), .image), b.item(URL(fileURLWithPath: "/old/song.mov"), .video), b.item(URL(fileURLWithPath: "/old/gone.png"), .image), b.item(URL(fileURLWithPath: "/old/sea.png"), .image)]
        b.bin(a); #expect(b.library.missing().count == 5)
        #expect(await b.library.relinkMissing(in: b.file("moved")) == 3)
        #expect(b.library.missing().map(\.name) == ["song", "gone"], "a sound never replaces a video")
        #expect(b.library.item(a[0].id)?.path == b.library.item(a[4].id)?.path)
        b.library.relink(a[3].id, to: place.appendingPathComponent("sky.jpg")); #expect(b.library.missing().map(\.name) == ["song"])
    }
    @Test func catalogReadsDetails() async throws {
        let b = Bench(), clip = try await b.clip(seconds: 1), bad = b.file("bad.mov"); try Data(repeating: 7, count: 5000).write(to: bad); Make.picture(b.file("p.png"), .green)
        let c = b.engine.catalog, turned = b.file("turned.mov"); try await Make.clip(turned, seconds: 0.5, turned: true) { _ in .red }
        let i = await c.read(b.item(clip)); #expect(abs((i.duration ?? 0) - 1) < 0.05 && i.size == CGSize(width: 320, height: 180) && i.problem == nil)
        #expect(await c.read(b.item(bad)).problem == .damaged); #expect(await c.read(b.item(b.file("no.mov"))).problem == .missing)
        #expect(await c.read(b.item(b.file("p.png"), .image)).size == CGSize(width: 64, height: 36)); #expect(await c.read(b.item(turned)).size == CGSize(width: 180, height: 320))
        let t = await c.thumbnail(b.item(clip)); #expect(t != nil && colour(t!).r > 0.8 && colour(t!).g < 0.2)
        #expect(await c.thumbnail(b.item(bad)) == nil)
    }
}

@MainActor @Test func aFileTheAppMayNotReadIsNamedAsSuch() throws {
    let dir = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-closed-\(UUID().uuidString)"), file = dir.appendingPathComponent("a.png")
    try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true); defer { try? FileManager.default.removeItem(at: dir) }
    try Data([1, 2, 3]).write(to: file); #expect(!MediaCatalog.isForbidden(file))
    try FileManager.default.setAttributes([.posixPermissions: 0], ofItemAtPath: file.path); #expect(MediaCatalog.isForbidden(file))
    #expect(!MediaCatalog.isForbidden(dir.appendingPathComponent("none.png")))
}
