import AppKit
import PDFKit
import Core
import ProFormat
import Render
import Testing
@testable import Interchange

/// A presentation with two groups, a disabled slide, a background, a macro and a field no program knows.
func sample(_ name: String = "Sample", media: URL? = nil, macro: String? = nil) -> ProPresentation {
    let b = DeckBuilder()
    var p = b.presentation(name, sections: [("Verse 1", [b.cue(b.boxes([("Original", "one\ntwo"), ("Armenian", "մեկ")])), b.cue(b.boxes([("Original", "three")]))]), ("Chorus", [b.cue(b.boxes([("Original", "four")])), b.cue(b.boxes([("Original", "hidden")]))])])
    p.cues[3].isEnabled = false
    if let media { p.cues[0].actions.append(ProAction.media(ProMedia(url: media, content: .image, size: ProSize(64, 36)))) }
    if let macro { var a = ProAction(kind: .macro); a.macro = (macro, "Lights"); p.cues[1].actions.append(a) }
    p.raw.set(777, string: "keep me")
    return p
}

@Suite struct Exports {
    @Test func textWithGroups() {
        let p = sample()
        #expect(Exporter.text(p) == "[Verse 1]\none\ntwo\nմեկ\n\nthree\n\n[Chorus]\nfour\n")
        #expect(Exporter.text(p, groupNames: false, skipsDisabled: false) == "one\ntwo\nմեկ\n\nthree\n\nfour\n\nhidden\n")
        let back = LyricParser.parse(Exporter.text(p))
        #expect(back.sections.map(\.name) == ["Verse 1", "Chorus"]); #expect(back.slideCount == 3)
    }
    @Test func backgroundStaysUntilReplaced() throws {
        let s = try Scratch(), u = try s.picture("bg.png")
        let e = Exporter.slides(sample(media: u), theme: nil)
        #expect(e.count == 3); #expect(e.map(\.media) == [u, u, u]); #expect(e.map(\.group) == ["Verse 1", "Verse 1", "Chorus"])
    }
    @Test func picturesInAFolder() async throws {
        let s = try Scratch(), u = try s.picture("bg.png", 64, 36, .systemRed)
        var o = ExportOptions(); o.format = .png; o.width = 480
        let f = try await Exporter.pictures(Exporter.slides(sample(media: u), theme: nil), name: "Sample", to: s.url, options: o, mediaFolder: s("Media"))
        let files = try FileManager.default.contentsOfDirectory(atPath: f.path).sorted()
        #expect(files == ["001 Verse 1.png", "002 Verse 1.png", "003 Chorus.png"]); #expect(f.lastPathComponent == "Sample")
        #expect(MediaSearch.pictureSize(f.appendingPathComponent(files[0])) == ProSize(480, 270))
        func corner(_ u: URL) throws -> NSColor { try #require(NSBitmapImageRep(data: Data(contentsOf: u))?.colorAt(x: 3, y: 3)?.usingColorSpace(.sRGB)) }
        #expect(try corner(f.appendingPathComponent(files[0])).redComponent > 0.8)
        o.transparent = true
        let g = try await Exporter.pictures(Exporter.slides(sample(media: u), theme: nil), name: "Sample", to: s.url, options: o, mediaFolder: s("Media"))
        #expect(g.lastPathComponent == "Sample 2"); #expect(try corner(g.appendingPathComponent(files[0])).alphaComponent == 0)
        await #expect(throws: ImportError.empty("None")) { try await Exporter.pictures([], name: "None", to: s.url, options: ExportOptions(), mediaFolder: s.url) }
    }
    @Test func pdfPages() async throws {
        let s = try Scratch(), slides = Exporter.slides(sample(), theme: nil); var o = ExportOptions(); o.format = .pdf; o.width = 640
        try await Exporter.pdf(slides, title: "Sample", to: s("one.pdf"), options: o, mediaFolder: s("Media"))
        let one = try #require(PDFDocument(url: s("one.pdf"))); #expect(one.pageCount == 3); #expect(one.page(at: 0)?.bounds(for: .mediaBox).size == CGSize(width: 960, height: 540))
        o.perPage = 2; try await Exporter.pdf(slides, title: "Sample", to: s("two.pdf"), options: o, mediaFolder: s("Media"))
        let two = try #require(PDFDocument(url: s("two.pdf"))); #expect(two.pageCount == 2); #expect(two.string?.contains("Chorus") == true)
        #expect(try FileManager.default.contentsOfDirectory(atPath: s.url.path).sorted() == ["one.pdf", "two.pdf"])
    }
}

@Suite @MainActor struct BundleTests {
    /// A workspace with one song that uses a picture and a macro, and a playlist.
    private func source(_ s: Scratch) throws -> (AppContext, URL, Playlist, MacroSpec) {
        let c = s.context("A"), ws = c.workspace, u = try s.picture("elsewhere/bg.png")
        let timer = TimerSpec(name: "Break", kind: .countdown(seconds: 300)); ws.timers.items = [timer]
        var macro = MacroSpec(name: "Lights"); macro.commands = [.timer(timer.id, .start)]; ws.macros.items = [macro, MacroSpec(name: "Unused")]
        let song = try ws.add(sample("Song", media: u, macro: macro.id), to: "Songs")
        var list = Playlist(name: "Sunday")
        list.items = [PlaylistItem(name: "Start", content: .header(.white)), PlaylistItem(name: "Song", content: .presentation(path: song.path, arrangement: nil)), PlaylistItem(name: "bg", content: .media(path: u.path))]
        ws.playlists.items = [list]
        return (c, song, list, macro)
    }
    @Test func playlistTravelsToAnotherMac() async throws {
        let s = try Scratch(), (a, song, list, macro) = try source(s), file = s("Sunday.amvonbundle"), before = try Tree.fingerprint(a.workspace.root)
        let r = try Bundles.write(.init(name: list.name, songs: [], playlist: list, workspace: a.workspace), to: file)
        #expect(r.count(.failed) == 0 && r.count(.note) == 0); #expect(try Tree.fingerprint(a.workspace.root) == before)
        let c = try Bundles.contents(file)
        #expect(c.songs.map(\.title) == ["Song"]); #expect(c.songs[0].library == "Songs"); #expect(c.media == 1 && c.macros == 1); #expect(c.playlists == ["Sunday"])
        let original = try Data(contentsOf: song)
        #expect(try ZipReader(url: file).data(c.songs[0].entry) == original) // byte for byte

        try FileManager.default.removeItem(at: s("elsewhere")) // the other Mac does not have this file
        let b = s.context("B")
        let first = try await Bundles.read(file, library: nil, policy: .skip, context: b)
        #expect(first.count(.failed) == 0, "\(first.text)")
        let there = b.workspace.librariesURL.appendingPathComponent("Songs/Song.pro"), p = try ProPresentation(data: Data(contentsOf: there))
        #expect(p.raw.string(777) == "keep me"); #expect(texts(p) == texts(try ProPresentation(data: original)))
        let media = b.workspace.mediaURL.appendingPathComponent("bg.png")
        #expect(MediaLink.references(in: p).map(\.url) == [media]); #expect(try Data(contentsOf: media) == Scratch.png(64, 36))
        #expect(b.workspace.macros.items.contains(macro)); #expect(!b.workspace.macros.items.contains { $0.name == "Unused" }); #expect(b.workspace.timers.items.contains { $0.name == "Break" })
        let got = try #require(b.workspace.playlists.items.first { $0.id == list.id })
        guard case .presentation(let path, _) = got.items[1].content, case .media(let m) = got.items[2].content else { Issue.record("wrong items"); return }
        #expect(path == there.path && m == media.path); #expect(got.items[0] == list.items[0])

        let after = try Tree.fingerprint(b.workspace.root)
        let again = try await Bundles.read(file, library: nil, policy: .keepBoth, context: b)
        #expect(again.count(.failed) == 0); #expect(again.text.contains("1 already here"))
        #expect(try Tree.fingerprint(b.workspace.root).keys.sorted() == after.keys.sorted()) // nothing is doubled
    }
    @Test func onTheSameMacNothingIsRelinked() async throws {
        let s = try Scratch(), (a, song, _, _) = try source(s), file = s("Song.amvonbundle"), b = s.context("B")
        _ = try Bundles.write(.init(name: "Song", songs: [song], workspace: a.workspace), to: file)
        _ = try await Bundles.read(file, library: "Mine", policy: .skip, context: b)
        #expect(try Data(contentsOf: b.workspace.librariesURL.appendingPathComponent("Mine/Song.pro")) == Data(contentsOf: song))
    }
    @Test func conflicts() async throws {
        let s = try Scratch(), (a, song, _, _) = try source(s), file = s("Song.amvonbundle")
        _ = try Bundles.write(.init(name: "Song", songs: [song], workspace: a.workspace), to: file)
        func run(_ policy: ConflictPolicy) async throws -> (AppContext, Report, Data) {
            let c = s.context("\(policy)"), mine = try c.workspace.add(sample("Song"), to: "Songs"), d = try Data(contentsOf: mine)
            return (c, try await Bundles.read(file, library: nil, policy: policy, context: c), d)
        }
        func files(_ c: AppContext) -> [String] { ((try? FileManager.default.contentsOfDirectory(atPath: c.workspace.librariesURL.appendingPathComponent("Songs").path)) ?? []).sorted() }
        func now(_ c: AppContext) throws -> Data { try Data(contentsOf: c.workspace.librariesURL.appendingPathComponent("Songs/Song.pro")) }
        let (skip, r1, d1) = try await run(.skip); #expect(files(skip) == ["Song.pro"]); #expect(try now(skip) == d1); #expect(r1.count(.skipped) == 1)
        let (both, _, d2) = try await run(.keepBoth); #expect(files(both) == ["Song 2.pro", "Song.pro"]); #expect(try now(both) == d2)
        let (rep, _, d3) = try await run(.replace); #expect(files(rep) == ["Song.pro"]); #expect(try now(rep) != d3)
        let kept = try FileManager.default.contentsOfDirectory(at: rep.workspace.backupsURL, includingPropertiesForKeys: nil).filter { $0.pathExtension == "pro" }
        #expect(kept.count == 1); #expect(try Data(contentsOf: kept[0]) == d3) // the replaced one is not lost
    }
    @Test func missingMediaIsReported() throws {
        let s = try Scratch(), (a, song, _, _) = try source(s); try FileManager.default.removeItem(at: s("elsewhere"))
        let r = try Bundles.write(.init(name: "Song", songs: [song, s("gone.pro")], workspace: a.workspace), to: s("x.amvonbundle"))
        #expect(r.lines.contains { $0.level == .note && $0.detail == "bg.png" }); #expect(r.lines.contains { $0.level == .failed && $0.text == "gone" })
        #expect(throws: ImportError.empty("None")) { try Bundles.write(.init(name: "None", songs: [], workspace: a.workspace), to: s("y.amvonbundle")) }
        #expect(!FileManager.default.fileExists(atPath: s("y.amvonbundle").path))
    }
    @Test func archivesOfOtherPrograms() async throws {
        let s = try Scratch(), u = URL(fileURLWithPath: "/Users/somebody/Pictures/lake.png"), b = s.context("B")
        let file = try zipped(s, [("Users/somebody/Songs/Lake.pro", sample("Lake", media: u).encoded()), ("Users/somebody/Pictures/lake.png", Scratch.png(64, 36)), ("__MACOSX/._Lake.pro", Data([1]))], "Lake.probundle")
        let c = try Bundles.contents(file); #expect(c.songs.map(\.title) == ["Lake"] && c.media == 1)
        let r = try await Bundles.read(file, library: "Songs", policy: .skip, context: b); #expect(r.count(.failed) == 0, "\(r.text)")
        let p = try ProPresentation(data: Data(contentsOf: b.workspace.librariesURL.appendingPathComponent("Songs/Lake.pro")))
        #expect(MediaLink.references(in: p).map(\.url) == [b.workspace.mediaURL.appendingPathComponent("lake.png")])
        // Paths inside such archives are never used, so a hostile one stays inside the library.
        let evil = try s.write("evil.probundle", patched(Data(contentsOf: zipped(s, [("aa/aa/aa/Evil.pro", sample("Evil").encoded())])), "aa/aa/aa/Evil.pro", "../../../Evil.pro"))
        _ = try await Bundles.read(evil, library: "Songs", policy: .skip, context: b)
        #expect(FileManager.default.fileExists(atPath: b.workspace.librariesURL.appendingPathComponent("Songs/Evil.pro").path)); #expect(!FileManager.default.fileExists(atPath: s("Evil.pro").path))
    }
    @Test func hostileBundles() async throws {
        let s = try Scratch(), b = s.context("B")
        #expect(throws: ArchiveError.notAnArchive) { try Bundles.contents(s.write("a.amvonbundle", "text")) }
        #expect(throws: ArchiveError.notAnArchive) { try Bundles.contents(zipped(s, [("manifest.json", Data("{}".utf8))], "b.amvonbundle")) }
        #expect(throws: ImportError.empty("c.zip")) { try Bundles.contents(zipped(s, [("read me.txt", Data())], "c.zip")) }
        var m = BundleManifest(name: "Evil"); m.presentations = [.init(path: "Presentations/a.pro", library: "../../../Outside")]; m.themes = []
        let e = JSONEncoder(); e.dateEncodingStrategy = .iso8601
        let u = try zipped(s, [("Presentations/a.pro", sample("a").encoded()), ("manifest.json", e.encode(m))], "d.amvonbundle")
        _ = try await Bundles.read(u, library: nil, policy: .skip, context: b)
        let all = try Tree.fingerprint(s.url).keys.map { URL(fileURLWithPath: $0).resolvingSymlinksInPath().path }.filter { $0.hasSuffix("a.pro") }
        #expect(all.count == 1); #expect(all.allSatisfy { $0.hasPrefix(b.workspace.librariesURL.resolvingSymlinksInPath().path) }, "\(all)")
        m.themes = ["../../Themes"]
        let t = try zipped(s, [("Presentations/a.pro", sample("a").encoded()), ("manifest.json", e.encode(m))], "e.amvonbundle")
        #expect(throws: ArchiveError.unsafePath("../../Themes")) { try Bundles.contents(t) }
        m.themes = []; m.version = 99
        #expect(throws: ArchiveError.self) { try Bundles.contents(zipped(s, [("Presentations/a.pro", Data()), ("manifest.json", e.encode(m))], "f.amvonbundle")) }
        let bad = try zipped(s, [("Presentations/bad.pro", Data([0xFF, 0xFF, 0xFF])), ("x.pro", sample("Good").encoded())], "g.probundle")
        let r = try await Bundles.read(bad, library: "Mixed", policy: .skip, context: b)
        #expect(r.count(.failed) == 1); #expect(FileManager.default.fileExists(atPath: b.workspace.librariesURL.appendingPathComponent("Mixed/x.pro").path))
    }
}
