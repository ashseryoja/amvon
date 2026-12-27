import AppKit
import Core
import Foundation
import ProFormat
import Render
import SwiftUI
import Testing
@testable import Interchange

/// Fills the folder named by AMVON_DEMO with made-up content, to look at the windows with `scripts/snap`.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_DEMO"] != nil)) @MainActor struct DemoWorkspace {
    static let song = """
    River Song

    Verse 1
    The morning opens like a door
    A river runs beside the road
    Վերջին աստղը մարում է լուռ
    Գետը հոսում է ճամփի մոտ

    Chorus
    Run, river, run to the open sea
    Carry the light of the day with me
    Հոսիր, գետ, հոսիր դեպի ծով
    Տար ինձ հետ լույսը օրվա

    Verse 2
    The evening gathers on the hill
    The lamps are lit and all is still
    Երեկոն իջնում է բլրին
    Լամպերը վառ են, ամեն ինչ լուռ է

    Chorus
    """
    @Test func make() async throws {
        let root = URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_DEMO"]!), s = try Scratch(), c = AppContext(workspace: Workspace(root: root.appendingPathComponent("Workspace"))), ws = c.workspace
        var o = LyricOptions(); o.twoLanguages = true
        for (i, n) in ["River Song", "Morning Light", "Open the Gates", "Quiet Harbour"].enumerated() { try ws.add(DeckBuilder(groups: ws.groupColors.items).presentation(n, deck: LyricParser.parse(Self.song.replacingOccurrences(of: "River Song", with: n), options: o)), to: i < 3 ? "Songs" : "Evening") }
        // A picture that is here, and three that are not.
        let sky = try s.picture("sky.png", 1280, 720), at = root.appendingPathComponent("Disk/Backgrounds"); try FileManager.default.createDirectory(at: at, withIntermediateDirectories: true)
        for n in ["sky.png", "field.png"] { try? FileManager.default.copyItem(at: sky, to: at.appendingPathComponent(n)) }
        for (n, m) in [("With sky", ["/Volumes/Old disk/sky.png", "/Volumes/Old disk/waves.mp4"]), ("With field", ["/Volumes/Old disk/field.jpg", "/Volumes/Old disk/sky.png"])] {
            var p = DeckBuilder().presentation(n, deck: LyricParser.parse(Self.song))
            for (i, f) in m.enumerated() { p.cues[i].actions.append(.media(ProMedia(url: URL(fileURLWithPath: f), content: f.hasSuffix("mp4") ? .video : .image, size: ProSize(1280, 720)))) }
            try ws.add(p, to: "Songs")
        }
        var p = Playlist(name: "Sunday, 10:00"); p.items = ws.presentations(in: ws.libraries.first { $0.name == "Songs" }!).map { PlaylistItem(name: $0.deletingPathExtension().lastPathComponent, content: .presentation(path: $0.path, arrangement: nil)) }; ws.playlists.items = [p]; ws.playlists.save()
        let st = Store<InterchangeSettings>(ws.root.appendingPathComponent("Settings/interchange.json"), defaults: [InterchangeSettings()]), shelf = BibleShelf(ws), keeper = BackupKeeper(c, settings: st, shelf: shelf)
        let hy = Bible(name: "Այգու գիրք", abbreviation: "ԱԳ", language: "hy", books: [.init(code: "JHN", name: "Հովհաննես", chapters: [[], [], (1...20).map { .init($0, "Գետի մասին տող \($0)։ Ջուրը հոսում է լուռ, և այգին ծաղկում է։") }])])
        var one = FakeBible.john; one.books[1].chapters[2] = (1...20).map { .init($0, "Line \($0) speaks of the river: it runs beside the road, and trees grow on both sides of the water.") }
        for (n, b) in [("garden", one), ("aygi", hy)] {
            let text = b.books.map { k in "\\id \(k.code) - \(b.name)\n\\h \(k.name)\n" + k.chapters.enumerated().filter { !$1.isEmpty }.map { i, v in "\\c \(i + 1)\n" + v.map { "\\v \($0.number) \($0.text)" }.joined(separator: "\n") }.joined(separator: "\n") }
            for (i, t) in text.enumerated() { try s.write("\(n)/\(i).usfm", t) }
            let r = try await shelf.add(s(n)); if n == "garden" { st.items[0].bible = r.info.id } else { st.items[0].secondBible = r.info.id }
        }
        st.items[0].recentPassages = ["John 3:1–4", "Genesis 1:1"]; st.save()
        try await keeper.make(.automatic); try await keeper.make(.manual)
        try ws.add(DeckBuilder().presentation("Newer song", deck: LyricParser.parse(Self.song)), to: "Songs"); try FileManager.default.removeItem(at: ws.librariesURL.appendingPathComponent("Songs/Morning Light.pro")); ws.timers.items.append(TimerSpec(name: "Break", kind: .countdown(seconds: 300))); ws.timers.save()
        try Data(Self.song.utf8).write(to: root.appendingPathComponent("River Song.txt")); try Data(Self.song.utf8).write(to: at.appendingPathComponent("Notes.txt"))
    }
}
extension DemoWorkspace {
    private func picture(_ view: some View, _ name: String, size: CGSize? = nil) async throws {
        let v = NSHostingView(rootView: view.background(DS.panel)); v.frame.size = size ?? v.fittingSize; v.appearance = NSAppearance(named: .darkAqua)
        for _ in 0..<3 { v.layoutSubtreeIfNeeded(); try await Task.sleep(for: .milliseconds(60)) } // what appears with onAppear
        let r = try #require(v.bitmapImageRepForCachingDisplay(in: v.bounds)); v.cacheDisplay(in: v.bounds, to: r)
        try r.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_DEMO"]!).appendingPathComponent(name + ".png"))
    }
    /// States a window snapshot does not reach: a popover, a chosen tab, options of rarer files.
    @Test func states() async throws {
        let s = try Scratch(), c = s.context(), m = InterchangeModel(c); m.bible.options.versesPerSlide = 2
        for n in ["a", "b"] { try s.write("\(n).usfm", "\\id JHN - Text \(n)\n\\c 1\n\\v 1 River \(n)"); await m.bible.add([s("\(n).usfm")]) }
        try await picture(ScriptureChoices(model: m, bible: m.bible), "popover")
        var p = Playlist(name: "Sunday"); p.items = [PlaylistItem(name: "One", content: .presentation(path: "/x/One.pro", arrangement: nil))]; c.workspace.playlists.items = [p, Playlist(name: "Evening")]
        let size = CGSize(width: 1000, height: 640)
        m.page = .export; m.exports.usesPlaylist = true; m.options.export.format = .png; try await picture(InterchangeWindow(model: m), "playlist", size: size)
        for n in ["Talk.pptx", "Photo.png", "Song.txt", "Ready.pro", "Clip.mp4", "Notes.pdf"] { try s.write("f/" + n, "x"); m.files.append(s("f/" + n)) }
        m.page = .files; try await picture(InterchangeWindow(model: m), "mixed", size: size)
    }
}
