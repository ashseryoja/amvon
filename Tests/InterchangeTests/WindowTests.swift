import AppKit
import Core
import ProFormat
import SwiftUI
import Testing
@testable import Interchange

@Suite @MainActor struct MixedFiles {
    @Test func aPileOfFiles() async throws {
        let s = try Scratch(), c = s.context(), shelf = BibleShelf(c.workspace)
        try s.write("in/song.txt", "Title\n\nVerse 1\nA line\n\nChorus\nAnother"); try s.write("in/ready.pro", sample("Ready").encoded()); try s.picture("in/a.png"); try s.picture("in/b.png"); try s.write("in/broken.pdf", "nothing"); try s.write("in/clip.mp4", "x"); try s.write("in/old.ppt", "x"); try s.write("in/.hidden.txt", "x"); try s.write("in/x.usfm", "\\id JHN - Garden\n\\c 1\n\\v 1 River")
        let all = FileImporter.expand([s("in")]); #expect(all.map(\.lastPathComponent) == ["a.png", "b.png", "broken.pdf", "old.ppt", "ready.pro", "song.txt", "x.usfm"]); #expect(FileImporter.expand([s("in/clip.mp4")]).count == 1)
        let r = await FileImporter.run(all + [s("in/clip.mp4")], options: .init(library: "Songs"), context: c, shelf: shelf)
        #expect(r.count(.done) == 4, "\(r.text)"); #expect(r.count(.failed) == 2); #expect(r.count(.skipped) == 1); #expect(shelf.list.items.map(\.name) == ["Garden"])
        let made = c.workspace.presentations(in: try #require(c.workspace.libraries.first { $0.name == "Songs" })); #expect(Set(made.map { $0.deletingPathExtension().lastPathComponent }) == ["in", "ready", "Title"]); #expect(r.opens != nil)
        #expect(try Data(contentsOf: made.first { $0.lastPathComponent == "ready.pro" }!) == Data(contentsOf: s("in/ready.pro")))
        #expect(await FileImporter.run([s("in/ready.pro")], options: .init(library: "Songs"), context: c, shelf: shelf).text.contains("already in"))
    }
    @Test func kinds() throws {
        let s = try Scratch(); let song = try zipped(s, [("a/One.pro", sample("One").encoded())], "songs.zip"), bible = try zipped(s, [("a.usfm", Data())], "b.zip"), other = try zipped(s, [("a.exe", Data())], "c.zip")
        #expect([song, bible, other].map(FileImporter.kind) == [.bundle, .bible, .other]); #expect(FileImporter.kind(s("X.PPTX")) == .powerPoint && FileImporter.kind(s("x.amvonbundle")) == .bundle && FileImporter.kind(s("x.JPG")) == .picture && FileImporter.kind(s("x")) == .other)
    }
}
@Suite @MainActor struct ExportRuns {
    private func setUp(_ s: Scratch) throws -> (AppContext, [ExportRun.Song], Playlist) {
        let c = s.context(), songs = try ["One", "Two"].map { ExportRun.Song(try c.workspace.add(sample($0), to: "Songs")) }; var p = Playlist(name: "Sunday"); p.items = songs.reversed().map { PlaylistItem(name: "x", content: .presentation(path: $0.url.path, arrangement: nil)) }
        try FileManager.default.createDirectory(at: s("out"), withIntermediateDirectories: true); return (c, songs, p)
    }
    private func names(_ u: URL) -> [String] { ((try? FileManager.default.contentsOfDirectory(atPath: u.path)) ?? []).sorted() }
    @Test func whereThingsGo() {
        #expect(ExportRun.singleFile(.pro, songs: 1, isPlaylist: false) == "pro"); #expect(ExportRun.singleFile(.pro, songs: 1, isPlaylist: true) == nil); #expect(ExportRun.singleFile(.pdf, songs: 5, isPlaylist: false) == nil); #expect(ExportRun.singleFile(.pdf, songs: 5, isPlaylist: true) == "pdf"); #expect(ExportRun.singleFile(.bundle, songs: 5, isPlaylist: false) == "amvonbundle"); #expect(ExportRun.singleFile(.png, songs: 1, isPlaylist: false) == nil)
    }
    @Test func severalPresentations() async throws {
        let s = try Scratch(), (c, songs, _) = try setUp(s); var o = ExportOptions(); o.width = 320
        for f in [ExportOptions.Format.pro, .text, .pdf, .png] { o.format = f; let r = await ExportRun.run(songs + [.init(s("absent.pro"))], playlist: nil, options: o, theme: nil, to: s("out"), context: c); #expect(r.count(.done) == 1 && r.count(.failed) == 1, "\(r.text)") }
        #expect(names(s("out")) == ["One", "One.pdf", "One.pro", "One.txt", "Two", "Two.pdf", "Two.pro", "Two.txt"]); #expect(names(s("out/One")).count == 3); #expect(try Data(contentsOf: s("out/One.pro")) == Data(contentsOf: songs[0].url))
    }
    @Test func aPlaylist() async throws {
        let s = try Scratch(), (c, _, p) = try setUp(s), songs = ExportRun.songs(of: p); var o = ExportOptions(); #expect(songs.map(\.url.lastPathComponent) == ["Two.pro", "One.pro"])
        o.format = .text; #expect(await ExportRun.run(songs, playlist: p, options: o, theme: nil, to: s("out/all.txt"), context: c).count(.failed) == 0); let t = try String(contentsOf: s("out/all.txt"), encoding: .utf8); #expect(t.hasPrefix("Two\n") && t.contains("\n\nOne\n"))
        o.format = .pro; let r = await ExportRun.run(songs, playlist: p, options: o, theme: nil, to: s("out"), context: c); #expect(names(s("out/Sunday")) == ["01 Two.pro", "02 One.pro"]); #expect(r.location?.lastPathComponent == "Sunday")
        o.format = .bundle; #expect(await ExportRun.run(songs, playlist: p, options: o, theme: nil, to: s("out/s.amvonbundle"), context: c).count(.failed) == 0); let b = try Bundles.contents(s("out/s.amvonbundle")); #expect(b.playlists == ["Sunday"] && b.songs.count == 2)
    }
}

@Suite @MainActor struct Interface {
    private func bible(_ s: Scratch) async throws -> (AppContext, InterchangeModel, BibleModel) {
        let c = s.context(), m = InterchangeModel(c), b = FakeBible.john.books[1]
        try s.write("b.usfm", "\\id JHN - Garden Text\n\\h John\n" + b.chapters.enumerated().map { i, v in "\\c \(i + 1)\n" + v.map { "\\v \($0.number) \($0.text)" }.joined(separator: "\n") }.joined(separator: "\n"))
        await m.bible.add([s("b.usfm")]); await m.bible.start(); return (c, m, m.bible)
    }
    /// Settings are saved a moment after a change: do it now, or the test folder would come back after it is removed.
    private func finish(_ m: InterchangeModel, _ s: Scratch) { m.settings.save(); withExtendedLifetime(s) {} }
    @Test func moduleRegistersItsPlaces() throws {
        let s = try Scratch(), c = s.context(), m = InterchangeModule(); m.activate(c)
        #expect(c.ui.entries(.window).map(\.id) == ["bible", "interchange"]); #expect(c.ui.entries(.settings).map(\.id) == ["interchange"]); #expect(c.ui.menuItems.filter { $0.menu == "File" }.count == 8)
        var opened: [String] = []; c.ui.openWindow = { opened.append($0) }; c.ui.menuItems.first { $0.title.hasPrefix("Find Missing") }?.action(); #expect(opened == ["interchange"])
    }
    @Test func bibleGoesOnAir() async throws {
        let s = try Scratch(), (c, m, b) = try await bible(s); defer { finish(m, s) }; #expect(b.first?.info.name == "Garden Text")
        b.query = "John 3:4-6"; #expect(b.slides.count == 3 && b.heading == "John 3:4–6"); #expect(b.liveIndex(c.live) == nil)
        b.step(1); #expect(b.liveIndex(c.live) == 0); b.show(2); #expect(b.liveIndex(c.live) == 2); b.step(1); #expect(b.liveIndex(c.live) == 2); b.step(-1); #expect(b.liveIndex(c.live) == 1)
        #expect(m.options.recentPassages == ["John 3:4–6"]); #expect(try FileManager.default.contentsOfDirectory(atPath: c.workspace.root.appendingPathComponent("Passages").path).count == 1)
        // Typing the next reference leaves the slide on air alone.
        let on = c.live.slide; b.query = "John 4"; #expect(c.live.slide == on); #expect(b.liveIndex(c.live) == nil && b.slides.count == 5)
        b.save(); #expect(b.saved?.lastPathComponent == "John 4.pro"); #expect(b.problem == nil)
    }
    @Test func bibleFinds() async throws {
        let s = try Scratch(), (_, m, b) = try await bible(s); defer { finish(m, s) }
        b.query = "John"; #expect(b.book?.code == "JHN" && b.slides.isEmpty); b.pick(chapter: 4); #expect(b.slides.count == 5); #expect(b.chapter?.chosen == [1, 2, 3, 4, 5])
        b.pick(verse: 2, upTo: false); #expect(b.query == "John 4:2"); b.pick(verse: 4, upTo: true); #expect(b.query == "John 4:2–4" && b.slides.count == 3); b.extend(); #expect(b.heading == "John 4:2–5"); #expect(b.following == nil)
        b.query = "John 3:20"; b.extend(); #expect(b.heading == "John 3:20–4:1")
        b.query = "number 7"; for _ in 0..<100 where b.hits.isEmpty { try await Task.sleep(for: .milliseconds(20)) }; let h = try #require(b.hits.first); #expect(b.total == 1); b.pick(h); #expect(b.heading == "John 3:7" && b.isPicked(h)); b.extend(); #expect(b.heading == "John 3:7–8")
        b.options.versesPerSlide = 2; #expect(b.slides.count == 1); m.shelf.discard = { try? FileManager.default.removeItem(at: $0) }; await b.remove(try #require(b.first?.info)); #expect(b.first == nil && b.slides.isEmpty)
    }
    @Test func settingsSurviveUnknownAndMissingFields() throws {
        let o = try JSONDecoder().decode(InterchangeSettings.self, from: Data(#"{"backupLimit":5,"future":1,"backupSchedule":"sometimes"}"#.utf8)); #expect(o.backupLimit == 5 && o.backupSchedule == .daily && o.lyrics == LyricOptions())
        var x = InterchangeSettings(); x.lyrics.twoLanguages = true; x.export.format = .pdf; x.scripture.versesPerSlide = 3; #expect(try JSONDecoder().decode(InterchangeSettings.self, from: JSONEncoder().encode(x)) == x)
    }
    @Test func titleOfADraft() { var d = TextDraft(); d.text = "First line\nsecond\n\nthird"; #expect(d.name(d.deck(LyricOptions())) == "First line"); d.title = " Own "; #expect(d.name(d.deck(LyricOptions())) == "Own") }
}
