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
    @Test func moduleRegistersItsPlaces() throws {
        let s = try Scratch(), c = s.context(), m = InterchangeModule(); m.activate(c)
        #expect(c.ui.entries(.window).map(\.id) == ["interchange"]); #expect(c.ui.entries(.mode).map(\.id) == ["bible"]); #expect(c.ui.finders["bible"] != nil); #expect(c.ui.entries(.settings).map(\.id) == ["interchange"]); #expect(c.ui.menuItems.filter { $0.menu == "File" }.count == 8)
        var opened: [String] = []; c.ui.openWindow = { opened.append($0) }; c.ui.menuItems.first { $0.title.hasPrefix("Find Missing") }?.action(); #expect(opened == ["interchange"])
    }
    @Test func settingsSurviveUnknownAndMissingFields() throws {
        let o = try JSONDecoder().decode(InterchangeSettings.self, from: Data(#"{"backupLimit":5,"future":1,"backupSchedule":"sometimes"}"#.utf8)); #expect(o.backupLimit == 5 && o.backupSchedule == .daily && o.lyrics == LyricOptions())
        var x = InterchangeSettings(); x.lyrics.twoLanguages = true; x.export.format = .pdf; x.scripture.versesPerSlide = 3; #expect(try JSONDecoder().decode(InterchangeSettings.self, from: JSONEncoder().encode(x)) == x)
    }
    @Test func titleOfADraft() { var d = TextDraft(); d.text = "First line\nsecond\n\nthird"; #expect(d.name(d.deck(LyricOptions())) == "First line"); d.title = " Own "; #expect(d.name(d.deck(LyricOptions())) == "Own") }
}
