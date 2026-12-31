import AppKit
import SwiftUI
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import Screens

/// Neutral content for tests and pictures: a song with two languages, a theme that hides one of them, two screens and a stage.
@MainActor enum Sample {
    static let verses = [("Morning light on quiet water", "Утренний свет на тихой воде"), ("Every colour finds its name", "Каждый цвет находит имя"), ("Hold the note and let it go", "Держи ноту и отпусти"), ("Slowly the whole valley wakes and the river answers with a song that nobody wrote down and everybody somehow knows", "Долина просыпается")]
    static func song(in ws: Workspace) throws -> URL {
        var p = ProPresentation(name: "Morning light")
        p.cues = verses.map { a, b in
            var c = ProCue.blank(size: ProSize(1920, 1080)), s = c.slide!
            s.elements = [textBox("Main", words(a, "Helvetica Neue", 90), ProRect(100, 120, 1720, 420)), textBox("Second", words(b, "Helvetica Neue", 60, ProColor(0.8, 0.85, 1)), ProRect(100, 600, 1720, 300))]
            var actions = c.actions; actions[0].slide = s; c.actions = actions
            return c
        }
        var verse = ProGroup(name: "Verse 1", color: ProColor(0.1, 0.5, 0.6)), chorus = ProGroup(name: "Chorus", color: ProColor(0.8, 0.4, 0.2))
        verse.cueIDs = Array(p.cues.prefix(2).map(\.id)); chorus.cueIDs = Array(p.cues.suffix(2).map(\.id)); p.groups = [verse, chorus]
        let url = ws.librariesURL.appendingPathComponent("Default/Morning light.pro")
        try p.encoded().write(to: url)
        return url
    }
    /// "Second" sits below the edge of the screen, "Main" has a small box and does not shrink its text.
    @discardableResult static func theme(in ws: Workspace, name: String = "Evening") throws -> ThemeReference {
        var s = ProSlide(size: ProSize(1920, 1080))
        let main = inCapitals(textBox("Main", words("Main text", "Georgia-Bold", 108, ProColor(1, 0.9, 0.7)), ProRect(92, 60, 1735, 448)))
        let second = textBox("Second", words("Second text", "Helvetica Neue", 42), ProRect(92, 1190, 1735, 100))
        s.elements = [second, main]
        var t = ProTheme(), one = ProTheme.Slide(raw: WireMessage()); one.name = "Two languages"; one.slide = s; t.slides = [one]
        let folder = ws.themesURL.appendingPathComponent(name); try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try t.encoded().write(to: folder.appendingPathComponent("Theme"))
        return ThemeReference(theme: name, slideID: t.slides[0].id)
    }
    static func model() throws -> ScreensModel {
        let c = temporaryContext(), ws = c.workspace, displays = FakeDisplays([.built, .projector])
        let m = ScreensModel(c, outputs: OutputController(c, source: displays, presenter: FakePresenter(), occupied: { [1] }, ask: { _, _, done in done(.keepFree) }))
        ws.screens.items[0].name = "Main wall"; ws.screens.items[0].outputs[0].assign(.projector)
        var side = ScreenSpec(name: "Side screens"); side.arrangement = .mirror; side.outputs = [OutputTarget(), OutputTarget()]; side.outputs[0].kind = .window; ws.screens.items.insert(side, at: 1)
        let ref = try theme(in: ws)
        var l = ws.looks.items[0]; l.name = "Songs"; var x = LookSpec.Screen(); x.theme = ref; l.screens[ws.screens.items[0].id] = x; var y = LookSpec.Screen(); y.layers = [.slide, .media]; l.screens[side.id] = y
        var talk = l; talk.id = UUID(); talk.name = "Talk"; talk.screens[side.id]?.layers = [.media]
        ws.looks.items = [l, talk]; c.live.lookID = l.id
        ws.timers.items = [TimerSpec(name: "Talk", kind: .countdown(seconds: 1200))]; c.live.timerText[ws.timers.items[0].id] = "18:42"
        let doc = try c.documents.document(song(in: ws)); c.documents.current = doc
        c.commands.show(cue: doc.sequence()[0].cue.id, in: doc)
        return m
    }
}
extension DisplayInfo {
    static let built = DisplayInfo(id: 1, uuid: "A", name: "Built-in display", frame: CGRect(x: 0, y: 0, width: 1512, height: 982), pixels: CGSize(width: 3024, height: 1964), refresh: 120, isMain: true)
    static let projector = DisplayInfo(id: 2, uuid: "B", name: "Projector", frame: CGRect(x: 1512, y: 0, width: 1920, height: 1080), pixels: CGSize(width: 1920, height: 1080), refresh: 60, isMain: false)
}

/// Draws every view of the module into a folder. Runs only when asked: AMVON_PICTURES=<folder> scripts/sw test --filter pictures
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_PICTURES"] != nil)) @MainActor struct Pictures {
    let folder = URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_PICTURES"] ?? "/tmp")
    func draw<V: View>(_ name: String, _ v: V, _ size: CGSize = CGSize(width: 1000, height: 680)) async throws {
        let root = VStack(spacing: 0) { v.frame(maxWidth: .infinity, maxHeight: .infinity).dsPanel().padding(8) }.background(Ground()).tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
        let w = NSWindow(contentRect: CGRect(origin: CGPoint(x: -5000, y: -5000), size: size), styleMask: [.borderless], backing: .buffered, defer: false)
        w.isReleasedWhenClosed = false; w.appearance = NSAppearance(named: .darkAqua); let host = NSHostingView(rootView: root); w.contentView = host; w.setContentSize(size)
        for _ in 0..<8 { host.layoutSubtreeIfNeeded(); try await Task.sleep(for: .milliseconds(150)) }
        let rep = try #require(host.bitmapImageRepForCachingDisplay(in: host.bounds)); host.cacheDisplay(in: host.bounds, to: rep)
        try rep.representation(using: .png, properties: [:])!.write(to: folder.appendingPathComponent(name + ".png"))
    }
    @Test func pictures() async throws {
        let m = try Sample.model(), ws = m.context.workspace
        m.section = .screens; try await draw("outputs", ScreensWindow(model: m))
        m.screen = ws.screens.items[1].id; try await draw("outputs-mirror", ScreensWindow(model: m))
        ws.screens.items[0].arrangement = .edgeBlend(overlap: 0.2); ws.screens.items[0].fitOutputs(); ws.screens.items[0].outputs[0].cornersEnabled = true; ws.screens.items[0].outputs[0].corners = [ProSize(0.08, 0.05), ProSize(0, 0.1), ProSize(-0.05, 0), ProSize(0, -0.04)]
        m.screen = ws.screens.items[0].id; m.outputs.setPattern(.grid, on: m.screen!); try await draw("outputs-blend", ScreensWindow(model: m)); m.outputs.setPattern(nil, on: m.screen!)
        m.tab = .corners; ws.screens.items[0].arrangement = .single; ws.screens.items[0].fitOutputs(); try await draw("outputs-corners", ScreensWindow(model: m)); m.tab = .hardware
        ws.screens.items[0].outputs[0].cornersEnabled = false
        m.section = .looks; try await draw("looks", ScreensWindow(model: m))
        m.looks.editLive { $0.screens[ws.screens.items[1].id]?.layers = [.slide] }; try await draw("looks-changed", ScreensWindow(model: m))
        m.section = .stage; try await draw("stage", ScreensWindow(model: m))
        m.layout = ws.stageLayouts.items[2].id; try await draw("stage-speaker", ScreensWindow(model: m))
        m.section = .masks; try await draw("masks-empty", ScreensWindow(model: m))
        var s = MaskArt.empty(ProSize(1920, 1080)); s.elements = [MaskArt.opening(.ellipse, frame: ProRect(500, 60, 960, 960), canvas: s.size), MaskArt.cover(.rounded, frame: ProRect(700, 700, 500, 200))]
        ws.masks.items = [MaskSpec(name: "Round wall", slide: s.raw.encoded())]; try await draw("masks", ScreensWindow(model: m))
        try await draw("settings", ScreensSettingsView(model: m).padding(24), CGSize(width: 700, height: 420))
        try await draw("picker", LookPicker(model: m), CGSize(width: 300, height: 80))
    }
}
