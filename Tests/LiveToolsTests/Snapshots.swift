import AppKit
import SwiftUI
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import LiveTools

/// Pictures of every view with neutral content, for looking at:  AMVON_SNAPSHOTS=<folder> … test --filter Snapshots
@MainActor @Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_SNAPSHOTS"] != nil)) struct Snapshots {
    let folder = URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_SNAPSHOTS"] ?? "/tmp")

    func sample() throws -> Bench {
        let b = Bench(), ws = b.ws
        let start = b.add(.countdown(seconds: 754)), talk = b.add(.countdown(seconds: 1800), overrun: true), doors = b.add(.until(secondsFromMidnight: 41_400)), up = b.add(.elapsed(from: 0, to: nil))
        for (i, n) in ["Start", "Talk", "Doors open", "Rehearsal"].enumerated() { ws.timers.items[i].name = n }
        for id in [start, doors] { b.engine.timer(id, .start) }; b.engine.timer(talk, .start); b.pass(1755); b.engine.timer(talk, .start); b.engine.timer(up, .start); b.pass(48); b.engine.timer(start, .reset); b.engine.timer(start, .start); b.pass(4)
        ws.messages.items = [MessageSpec(name: "Car", template: "Please move the car {Plate}"), MessageSpec(name: "Break", template: "Back in {timer:\(start.uuidString)}"), MessageSpec(name: "Welcome", template: "Welcome! It is {clock}")]
        ws.messages.items[1].autoClearAfter = 60
        b.tools.settings.setOptions(MessageOptions(values: ["Plate": "A 123 BC"]), for: ws.messages.items[0].id)
        let size = ProSize(1920, 1080); var lower = PropArt.text("Guest name", on: size), e = lower.elements[0]
        PropArt.setAlignment(&e, .left); e.fillEnabled = true; e.fillColor = ProColor(0.1, 0.2, 0.5, 0.9); lower.elements = [e]
        var badge = PropArt.shape(.rounded, on: size); badge.elements[0] = PropArt.place(badge.elements[0], .topTrailing, on: size); badge.elements[0].fillColor = ProColor(0.9, 0.5, 0.2); var t = PropArt.text("New", on: size).elements[0]; t.frame = badge.elements[0].frame; badge.elements.append(t)
        var clock = PropArt.text("10:00", on: size); PropArt.setLink(&clock.elements[0], .clock, timers: [])
        for (n, s, c) in [("Lower third", lower, "Default"), ("Badge", badge, "Default"), ("Clock", clock, "Sunday")] { var p = PropSpec(name: n, slide: s.raw.encoded()); p.collection = c; ws.props.items.append(p) }
        for (i, x) in [("Walk in", "door.left.hand.open", ProColor(0.4, 0.75, 0.6)), ("Lights down", "lightbulb.slash", ProColor(0.6, 0.5, 0.9)), ("Song", "music.note", ProColor(0.3, 0.6, 0.95)), ("Talk with a rather long name", "person.wave.2", ProColor(0.95, 0.6, 0.3)), ("End", "flag.checkered", ProColor(0.9, 0.4, 0.5))].enumerated() {
            var m = MacroSpec(name: x.0); m.symbol = x.1; m.color = x.2; m.collection = i < 3 ? "Default" : "Evening"; ws.macros.items.append(m)
        }
        let d = try b.context.documents.create(named: "Sample song", in: ws.libraries[0]); b.context.documents.current = d
        d.edit("Fill") { p in p.cues[0].slide = lower; for _ in 0..<3 { var c = ProCue.blank(size: size); c.slide = badge; p.cues.append(c); p.groups[0].cueIDs.append(c.id) } }
        ws.stageLayouts.items = [StageLayoutSpec(name: "Band")]
        ws.macros.items[0].commands = [.timer(start, .start), .message(ws.messages.items[0].id, tokens: [:]), .prop(ws.props.items[0].id, on: true), .look(ws.looks.items[0].id), .slide(presentation: d.url.path, cue: d.content.cues[0].id), .midi([0x90, 60, 100]), .stageMessage("Two minutes"), .stageLayout(screen: ws.screens.items[1].id, layout: ws.stageLayouts.items[0].id), .audio(MediaItem(name: "Walk-in music", path: "/missing.mp3", kind: .audio)), .record(true)]
        b.tools.settings.config.macroShortcuts[ws.macros.items[0].id] = KeyShortcut(18, [.control, .option])
        var g = ClearGroupSpec(name: "Words only", layers: [.slide, .messages]); g.symbol = "textformat"; ws.clearGroups.items.append(g); b.tools.settings.config.clearShortcuts[ws.clearGroups.items[0].id.uuidString] = KeyShortcut(101, []); b.tools.settings.config.clearColors[g.id.uuidString] = ProColor(0.4, 0.75, 0.6)
        _ = b.run(.message(ws.messages.items[0].id, tokens: [:])); _ = b.run(.prop(ws.props.items[0].id, on: true)); b.live.slide = LiveSlide(document: d.url, cueID: d.content.cues[0].id, slide: lower)
        for s in ["Five minutes left", "Please come to the front", "Two minutes"] { _ = b.run(.stageMessage(s)) }
        b.tools.settings.config.stageNotes[2].isPinned = true
        b.engine.update()
        return b
    }
    func draw<V: View>(_ name: String, _ size: CGSize, _ view: V) async throws {
        let root = view.frame(width: size.width, height: size.height).dsPanel().padding(8).background(DS.bg).tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
        let w = NSWindow(contentRect: CGRect(x: -5000, y: -5000, width: size.width + 16, height: size.height + 16), styleMask: [.borderless], backing: .buffered, defer: false)
        w.isReleasedWhenClosed = false; w.appearance = NSAppearance(named: .darkAqua); let v = NSHostingView(rootView: root); w.contentView = v
        w.orderBack(nil); try await Task.sleep(for: .milliseconds(300)); w.displayIfNeeded()
        let rep = try #require(v.bitmapImageRepForCachingDisplay(in: v.bounds)); v.cacheDisplay(in: v.bounds, to: rep)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try #require(rep.representation(using: .png, properties: [:])).write(to: folder.appendingPathComponent(name + ".png")); w.close()
    }
    @Test func panels() async throws {
        let b = try sample(), t = b.tools, s = CGSize(width: 328, height: 560)
        try await draw("panel-timers", s, TimersPanel(t)); try await draw("panel-messages", s, MessagesPanel(t)); try await draw("panel-props", s, PropsPanel(t))
        try await draw("panel-macros", s, MacrosPanel(t)); t.settings.config.macrosAsList = true; try await draw("panel-macros-list", s, MacrosPanel(t))
        try await draw("panel-clear", s, ClearPanel(t)); try await draw("panel-stage", s, StageMessagePanel(t))
        let e = Bench(); try await draw("empty-timers", s, TimersPanel(e.tools)); try await draw("empty-props", s, PropsPanel(e.tools)); try await draw("empty-stage", s, StageMessagePanel(e.tools))
    }
    @Test func window() async throws {
        let b = try sample(), t = b.tools, s = CGSize(width: 984, height: 624)
        for x in Router.Section.allCases { t.router.section = x; try await draw("window-\(x.rawValue)", x == .macros ? CGSize(width: 984, height: 980) : s, LiveToolsWindow(t)) }
        t.router.section = .messages; t.router.selection[.messages] = b.ws.messages.items[1].id.uuidString; try await draw("window-messages-timer", s, LiveToolsWindow(t))
        t.router.section = .props; let p = b.ws.props.items[0]
        try await draw("prop-text", CGSize(width: 272, height: 620), ElementHost(tools: t, element: PropArt.slide(p.slide).elements[0])); try await draw("prop-shape", CGSize(width: 272, height: 420), ElementHost(tools: t, element: PropArt.slide(b.ws.props.items[1].slide).elements[0]))
        let e = Bench(); e.tools.router.section = .messages; try await draw("window-empty", s, LiveToolsWindow(e.tools))
    }
    @Test func others() async throws {
        let b = try sample(), t = b.tools
        try await draw("settings", CGSize(width: 620, height: 1040), LiveToolsSettingsPage(tools: t, settings: t.settings).padding(24).frame(maxHeight: .infinity, alignment: .top))
        try await draw("copy-slide", CGSize(width: 640, height: 480), SlideCopySheet(tools: t))
        try await draw("symbols", CGSize(width: 330, height: 330), SymbolGrid(symbol: .constant("bolt")) {})
        try await draw("presentations", CGSize(width: 340, height: 360), PresentationList(tools: t, current: "") { _ in })
        _ = b.run(.macro(id: "X", name: "Lights up")); b.ws.macros.items[1].commands = [.look(UUID())]; _ = b.run(.macro(id: b.ws.macros.items[1].id, name: ""))
        try await draw("problems", CGSize(width: 340, height: 420), ProblemList(tools: t, problems: t.problems).frame(maxHeight: .infinity, alignment: .top)); try await draw("badge", CGSize(width: 120, height: 48), ProblemBadge(tools: t, problems: t.problems))
    }
}
private struct ElementHost: View {
    let tools: LiveTools; @State var element: ProElement
    var body: some View { VStack(alignment: .leading, spacing: DS.Space.m) { ElementFields(tools: tools, timers: tools.context.workspace.timers.items, size: ProSize(1920, 1080), element: $element) }.padding(DS.Space.l).frame(maxHeight: .infinity, alignment: .top) }
}
