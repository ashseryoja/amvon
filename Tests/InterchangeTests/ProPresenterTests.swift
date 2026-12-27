import AppKit
import Core
import ProFormat
import Testing
@testable import Interchange

/// A made-up ProPresenter workspace with a little of everything.
struct FakeWorkspace {
    static let macro = "11111111-1111-4111-8111-111111111111", lost = "22222222-2222-4222-8222-222222222222", screen = "33333333-3333-4333-8333-333333333333", stage = "44444444-4444-4444-8444-444444444444"
    static let look = "55555555-5555-4555-8555-555555555555", timer = "66666666-6666-4666-8666-666666666666", message = "77777777-7777-4777-8777-777777777777", prop = "88888888-8888-4888-8888-888888888888", list = "99999999-9999-4999-8999-999999999999", layout = "AAAAAAAA-AAAA-4AAA-8AAA-AAAAAAAAAAAA", clear = "BBBBBBBB-BBBB-4BBB-8BBB-BBBBBBBBBBBB"
    let source: ProPresenterSource, themeSlide: String, picture: URL
    static func named(_ id: String, _ name: String, _ more: (inout WireMessage) -> Void = { _ in }) -> WireMessage { raw { $0.set(1, message: uuidMessage(id)); $0.set(2, string: name); more(&$0) } }
    static func color(_ r: Float, _ g: Float, _ b: Float) -> WireMessage { ProColor(Double(r), Double(g), Double(b)).raw }

    @MainActor init(_ s: Scratch) throws {
        let root = "PP/", picture = try s.picture("pictures/lake.png"); self.picture = picture
        func put(_ path: String, _ m: WireMessage) throws { try s.write(root + path, m.encoded()) }
        // Two songs; the second one calls a macro whose definition is gone.
        try s.write(root + "Libraries/Songs/One.pro", sample("One", media: picture, macro: Self.macro).encoded())
        try s.write(root + "Libraries/Songs/Two.pro", sample("Two", macro: Self.lost).encoded())
        try s.write(root + "Libraries/Songs/notes.txt", "x"); try s.write(root + "Libraries/Other/Three.pro", sample("Three").encoded())
        // A theme with two slides and a picture of its own.
        let b = DeckBuilder(); let asset = try s.picture(root + "Themes/Plain/Assets/paper.png")
        let slides = [b.cue(b.boxes([("Original", "Text")])).slide!, b.cue(elements: [b.picture(asset, pixels: ProSize(64, 36))] + b.boxes([("Original", "Text"), ("Armenian", "Text")]).map(b.element)).slide!]
        let themeSlide = slides[1].id; self.themeSlide = themeSlide
        try put("Themes/Plain/Theme", raw { m in m.set(3, messages: slides.enumerated().map { i, s in var w = s.raw; w.set(2, string: "Slide \(i + 1)"); return w }) })
        let themeURL = s(root + "Themes/Plain/Theme").absoluteString

        func ref(_ id: String, _ name: String) -> WireMessage { Self.named(id, name) }
        try put("Configuration/Groups", raw { $0.set(1, messages: [Self.named(newProID(), "Verse") { $0.set(3, message: Self.color(1, 0, 0)); $0.set(4, message: raw { $0.set(1, int: 22) }) }, Self.named(newProID(), "Припев") { $0.set(3, message: Self.color(0, 1, 0)) }]) })
        try put("Configuration/Labels", raw { $0.set(1, messages: [Self.named(newProID(), "Key change") { $0.set(3, message: Self.color(0, 0, 1)) }]) })
        try put("Configuration/Timers", raw { $0.set(3, messages: [
            Self.named(Self.timer, "Break") { $0.set(10, message: raw { $0.set(1, message: raw { $0.set(1, double: 300) }); $0.set(4, int: 1) }) },
            Self.named(newProID(), "Evening") { $0.set(10, message: raw { $0.set(2, message: raw { $0.set(1, double: 7 * 3600); $0.set(2, int: 1) }) }) },
            Self.named(newProID(), "Strange") { $0.set(10, message: raw { $0.set(9, int: 1) }) }]) })
        try put("Configuration/Messages", raw { $0.set(2, messages: [Self.named(Self.message, "Car") { $0.set(3, double: 20); $0.set(9, int: 1); $0.set(10, string: "Owner of ${plate}, please come. ${time}")
            $0.set(11, messages: [raw { $0.set(1, message: uuidMessage("plate")); $0.set(2, message: raw { $0.set(1, string: "Plate") }) }, raw { $0.set(1, message: uuidMessage("time")); $0.set(4, message: raw { $0.set(1, int: 1) }) }]) }]) })
        try put("Configuration/Props", raw { $0.set(2, messages: [Self.named(Self.prop, "Logo") { $0.set(10, messages: [raw { $0.set(9, int: 6); $0.set(23, message: raw { $0.set(3, message: raw { $0.set(1, message: b.cue(elements: [b.picture(picture, pixels: ProSize(64, 36))]).slide!.raw.message(1)) }) }) }]) }]) })
        try put("Configuration/ClearGroups", raw { $0.set(2, messages: [Self.named(Self.clear, "Words") { $0.set(3, messages: [raw { $0.set(2, int: 5) }, raw { $0.set(2, int: 7) }]) }]) })
        func action(_ type: Int, _ more: (inout WireMessage) -> Void) -> WireMessage { raw { $0.set(1, message: uuidMessage(newProID())); $0.set(6, int: 1); $0.set(9, int: type); more(&$0) } }
        try put("Configuration/Macros", raw { $0.set(2, messages: [Self.named(Self.macro, "Lights") { $0.set(3, message: Self.color(1, 1, 0)); $0.set(4, messages: [
            action(3) { $0.set(25, message: raw { $0.set(2, int: 0); $0.set(4, message: ref(Self.timer, "Break")) }) }, action(5) { $0.set(26, message: raw { $0.set(2, int: 2) }) }, action(18) { $0.set(37, message: raw { $0.set(1, message: ref(Self.look, "Default")) }) }, action(99) { _ in }]) }])
            $0.set(3, messages: [Self.named(newProID(), "Service") { $0.set(3, messages: [raw { $0.set(1, message: uuidMessage(Self.macro)) }]) }]) })
        try put("Configuration/Stage", raw { $0.set(2, messages: [Self.named(Self.layout, "Singer") { $0.set(3, message: b.cue(b.boxes([("Words", "Current")])).slide!.raw.message(1)) }]) })
        func screen(_ id: String, _ name: String, _ type: Int) -> WireMessage { raw { $0.set(1, string: name); $0.set(2, int: type); $0.set(7, message: uuidMessage(id)); $0.set(3, message: raw { $0.set(1, messages: [raw { $0.set(2, string: "Display"); $0.set(4, message: raw { $0.set(2, message: raw { $0.set(1, double: 1280); $0.set(2, double: 720) }) }); $0.set(14, message: raw { $0.set(1, string: "Projector"); $0.set(8, int: 1) }) }]) }) } }
        func look(_ id: String, _ name: String, _ slide: String) -> WireMessage { Self.named(id, name) { $0.set(5, double: 0.5); $0.set(3, messages: [raw { $0.set(1, message: uuidMessage(Self.screen)); $0.set(4, int: 1); $0.set(7, int: 1); $0.set(5, message: raw { $0.set(1, string: themeURL); $0.set(3, int: 1) }); $0.set(6, message: uuidMessage(slide)) }]) } }
        try put("Configuration/Workspace", raw {
            $0.set(1, messages: [screen(Self.screen, "Hall", 1), screen(Self.stage, "Stage", 2)])
            $0.set(2, messages: [look(newProID(), "Quiet", slides[0].id), look(Self.look, "Default", slides[0].id)])
            var live = look("CCCCCCCC-CCCC-4CCC-8CCC-CCCCCCCCCCCC", "Default", themeSlide); live.set(4, message: uuidMessage(Self.look)); $0.set(3, message: live)
            $0.set(6, messages: [raw { $0.set(1, message: ref(Self.stage, "Stage")); $0.set(2, message: ref(Self.layout, "Singer")) }]) })
        func tree(_ lists: [WireMessage]) -> WireMessage { raw { $0.set(3, message: raw { $0.set(12, message: raw { $0.set(1, messages: lists) }) }) } }
        let song = s(root + "Libraries/Songs/One.pro")
        try put("Playlists/Library", tree([Self.named(newProID(), "Services") { $0.set(3, int: 2); $0.set(12, message: raw { $0.set(1, messages: [Self.named(Self.list, "Sunday") { $0.set(3, int: 1); $0.set(13, message: raw { $0.set(1, messages: [
            Self.named(newProID(), "Welcome") { $0.set(3, message: raw { $0.set(1, message: Self.color(0, 1, 1)) }) },
            Self.named(newProID(), "One") { $0.set(4, message: raw { $0.set(1, message: raw { $0.set(1, string: "file:///Users/somebody/Library/PP/Libraries/Songs/\(song.lastPathComponent)"); $0.set(3, int: 1) }) }) },
            Self.named(newProID(), "Gone") { $0.set(4, message: raw { $0.set(1, message: raw { $0.set(1, string: "file:///x/Libraries/Songs/Gone.pro"); $0.set(3, int: 1) }) }) }]) }) }]) }) }]))
        try put("Playlists/Media", tree([Self.named(newProID(), "Loops") { $0.set(3, int: 1); $0.set(13, message: raw { $0.set(1, messages: [Self.named(newProID(), "Lake") { $0.set(5, message: raw { $0.set(10, messages: [ProAction.media(ProMedia(url: picture, content: .image, size: ProSize(64, 36))).raw]) }) }]) }) }]))
        source = ProPresenterSource(root: s("PP"))
    }
}

@Suite @MainActor struct ProPresenterImports {
    private func run(_ f: FakeWorkspace, _ c: AppContext, _ change: (inout ProPresenterOptions) -> Void = { _ in }) async -> Report {
        var o = ProPresenterOptions(); change(&o)
        return await ProPresenterImporter(f.source, options: o, workspace: c.workspace, documents: c.documents).run(f.source.inventory())
    }
    @Test func inventoryCountsEverything() throws {
        let s = try Scratch(), f = try FakeWorkspace(s), i = f.source.inventory()
        #expect(ProPresenterSource.looksLikeWorkspace(f.source.root)); #expect(i.presentationCount == 3); #expect(i.libraries.map(\.name) == ["Other", "Songs"]); #expect(i.libraries[1].others == ["notes.txt"]); #expect(i.themes == ["Plain"])
        #expect(i.missingMacros.map(\.id) == [FakeWorkspace.lost]); #expect(i.mediaFiles.count == 1); #expect(i.problems.isEmpty && i.damaged.isEmpty)
        for (k, n) in [ProPresenterCategory.macros: 1, .props: 1, .messages: 1, .timers: 2, .groups: 2, .labels: 1, .clearGroups: 1, .stageLayouts: 1, .screens: 2, .playlists: 1, .mediaPlaylists: 1] { #expect(i.counts[k] == n, "\(k)") }
    }
    @Test func everythingArrives() async throws {
        let s = try Scratch(), f = try FakeWorkspace(s), c = s.context(), ws = c.workspace, before = try Tree.fingerprint(f.source.root)
        let r = await run(f, c); #expect(r.count(.failed) == 0, "\(r.text)")
        #expect(try Tree.fingerprint(f.source.root) == before)
        for n in ["Songs/One", "Songs/Two", "Other/Three"] { #expect(try Data(contentsOf: ws.librariesURL.appendingPathComponent(n + ".pro")) == Data(contentsOf: f.source.file("Libraries/\(n).pro"))) }
        #expect(ws.groupColors.items == [NamedColor("Verse", ProColor(1, 0, 0), key: "V"), NamedColor("Припев", ProColor(0, 1, 0))]); #expect(ws.slideLabels.items.map(\.name) == ["Key change"])
        #expect(ws.timers.items.map(\.name) == ["Break", "Evening"]); #expect(ws.timers.items[0].kind == .countdown(seconds: 300) && ws.timers.items[0].allowsOverrun); #expect(ws.timers.items[1].kind == .until(secondsFromMidnight: 19 * 3600)); #expect(r.text.contains("Strange"))
        #expect(ws.messages.items.map(\.template) == ["Owner of {Plate}, please come. {clock}"]); #expect(ws.messages.items[0].autoClearAfter == 20)
        #expect(ws.props.items.map(\.name) == ["Logo"]); #expect(try MediaLink.references(in: ws.props.items[0].slide).map(\.url) == [f.picture])
        #expect(ws.clearGroups.items.first { $0.name == "Words" }?.layers == [.slide, .messages])
        let m = try #require(ws.macros.items.first { $0.id == FakeWorkspace.macro })
        #expect(m.name == "Lights" && m.collection == "Service"); #expect(m.commands == [.timer(UUID(uuidString: FakeWorkspace.timer)!, .start), .clear(.media), .look(UUID(uuidString: FakeWorkspace.look)!)]); #expect(r.text.contains("type 99"))
        #expect(ws.macros.items.contains { $0.id == FakeWorkspace.lost && $0.name == "Lights" && $0.commands.isEmpty })
        #expect(ws.stageLayouts.items.map(\.name) == ["Singer"]); #expect(ws.stageLayouts.items[0].boxes.count == 1)
        #expect(ws.screens.items.map(\.name) == ["Hall", "Stage"]); #expect(ws.screens.items[0].size == ProSize(1280, 720)); #expect(ws.screens.items[1].stageLayout == UUID(uuidString: FakeWorkspace.layout))
        // The Look in use comes first and keeps the theme slide chosen for the screen.
        #expect(ws.looks.items.map(\.name) == ["Default (in use)", "Quiet", "Default"]); let x = try #require(ws.looks.items[0].screens[UUID(uuidString: FakeWorkspace.screen)!])
        #expect(x.theme == ThemeReference(theme: "Plain", slideID: f.themeSlide)); #expect(x.layers == [.audio, .media, .slide]); #expect(ws.themeSlide(x.theme)?.elements.count == 3)
        let paper = try #require(MediaLink.references(in: ws.theme("Plain")!.slides[1].raw).first?.url); #expect(paper.path.hasPrefix(ws.themesURL.path) && FileManager.default.fileExists(atPath: paper.path))
        let p = try #require(ws.playlists.items.first); #expect(p.name == "Sunday" && p.folder == "Services" && p.items.map(\.name) == ["Welcome", "One", "Gone"])
        guard case .presentation(let path, _) = p.items[1].content else { Issue.record("not a presentation"); return }
        #expect(path == ws.librariesURL.appendingPathComponent("Songs/One.pro").path); #expect(r.lines.contains { $0.detail == "Gone" })
        #expect(ws.media.items.map(\.name) == ["Loops"]); #expect(ws.media.items[0].items.map(\.path) == [f.picture.path])
    }
    @Test func runningAgain() async throws {
        let s = try Scratch(), f = try FakeWorkspace(s)
        for policy in ConflictPolicy.allCases {
            let c = s.context("\(policy)"), ws = c.workspace; _ = await run(f, c)
            let same = try Tree.fingerprint(ws.root).keys.sorted()
            let idle = await run(f, c) { $0.policy = policy }
            #expect(idle.text.range(of: "\\d (added|copied|replaced)", options: .regularExpression) == nil, "\(idle.text)"); #expect(try Tree.fingerprint(ws.root).keys.sorted() == same)
            // Now something differs on this side.
            let song = ws.librariesURL.appendingPathComponent("Songs/One.pro"), mine = sample("Mine").encoded(); try mine.write(to: song)
            ws.timers.items[0].name = "My break"; let theirs = try Data(contentsOf: f.source.file("Libraries/Songs/One.pro"))
            for _ in 0..<2 { let r = await run(f, c) { $0.policy = policy }; #expect(r.count(.failed) == 0) } // twice, so copies would pile up if they could
            let files = try FileManager.default.contentsOfDirectory(atPath: song.deletingLastPathComponent().path).sorted(), now = try Data(contentsOf: song)
            switch policy {
            case .skip: #expect(now == mine); #expect(files == ["One.pro", "Two.pro"]); #expect(ws.timers.items.map(\.name) == ["My break", "Evening"])
            case .replace: #expect(now == theirs); #expect(files == ["One.pro", "Two.pro"]); #expect(ws.timers.items.map(\.name) == ["Break", "Evening"])
                #expect(try FileManager.default.contentsOfDirectory(at: ws.backupsURL, includingPropertiesForKeys: nil).contains { try Data(contentsOf: $0) == mine })
            case .keepBoth: #expect(now == mine); #expect(files == ["One 2.pro", "One.pro", "Two.pro"]); #expect(ws.timers.items.map(\.name) == ["My break", "Evening", "Break 2"])
            }
        }
    }
    @Test func onlyWhatWasChosen() async throws {
        let s = try Scratch(), f = try FakeWorkspace(s), c = s.context(), ws = c.workspace
        _ = await run(f, c) { $0.categories = [.libraries, .timers]; $0.libraries = ["Other"] }
        #expect(ws.libraries.map(\.name) == ["Default", "Other"]); #expect(ws.timers.items.count == 2); #expect(ws.macros.items.isEmpty && ws.playlists.items.isEmpty && ws.themeNames().isEmpty && ws.props.items.isEmpty); #expect(ws.screens.items.map(\.name) == ["Main", "Stage"])
        let d = s.context("Looks"); _ = await run(f, d) { $0.categories = [.looks, .screens] }
        #expect(d.workspace.themeNames() == ["Plain"]) // a Look brings its theme along
    }
    @Test func mediaCanComeAlong() async throws {
        let s = try Scratch(), f = try FakeWorkspace(s), c = s.context(), ws = c.workspace
        let r = await run(f, c) { $0.copiesMedia = true }; let copy = ws.mediaURL.appendingPathComponent("lake.png")
        #expect(r.count(.failed) == 0); #expect(try Data(contentsOf: copy) == Data(contentsOf: f.picture)); #expect(ws.media.items[0].items.map(\.path) == [copy.path]); #expect(try MediaLink.references(in: ws.props.items[0].slide).map { $0.url.path } == [copy.path])
        // Songs are not touched: the picture is found by its name in the media folder.
        #expect(try Data(contentsOf: ws.librariesURL.appendingPathComponent("Songs/One.pro")) == Data(contentsOf: f.source.file("Libraries/Songs/One.pro")))
    }
    @Test func damagedFilesAreReported() async throws {
        let s = try Scratch(), f = try FakeWorkspace(s), c = s.context()
        for n in ["Configuration/Timers", "Configuration/Workspace", "Playlists/Library", "Themes/Plain/Theme"] { try s.write("PP/" + n, Data([0xFF, 0x01, 0x99, 0xFF, 0xFF])) }
        try s.write("PP/Libraries/Songs/Two.pro", Data([0x0A, 0xFF, 0xFF, 0xFF]))
        let i = f.source.inventory(); #expect(i.damaged == ["Two.pro"]); #expect(i.problems.count >= 3)
        let r = await run(f, c)
        #expect(r.count(.failed) >= 3, "\(r.text)"); #expect(r.lines.contains { $0.level == .note && $0.detail == "Two.pro" }); #expect(c.workspace.macros.items.count >= 1); #expect(c.workspace.screens.items.map(\.name) == ["Main", "Stage"])
    }
    @Test func folderInsideItselfIsRefused() async throws {
        let s = try Scratch(), f = try FakeWorkspace(s), c = s.context("PP/Amvon")
        let r = await run(f, c); #expect(r.count(.failed) == 1); #expect(c.workspace.libraries.map(\.name) == ["Default"])
    }
}
