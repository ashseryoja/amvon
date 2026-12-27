import AppKit
import SwiftUI
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import LiveTools

/// Clicks and types into views in a window nobody sees.
@MainActor final class Stage {
    let window: NSWindow, root: NSView
    init<V: View>(_ v: V, _ size: CGSize = CGSize(width: 900, height: 900)) {
        window = NSWindow(contentRect: CGRect(origin: CGPoint(x: -6000, y: -6000), size: size), styleMask: [.titled], backing: .buffered, defer: false)
        root = NSHostingView(rootView: v.frame(width: size.width, height: size.height)); window.contentView = root; window.isReleasedWhenClosed = false; window.orderBack(nil)
    }
    func settle(_ ms: Int = 60) async { try? await Task.sleep(for: .milliseconds(ms)); window.layoutIfNeeded(); root.layoutSubtreeIfNeeded() }
    func all<T: NSView>(_ t: T.Type) -> [T] { var out: [T] = [], queue = [root]; while !queue.isEmpty { let v = queue.removeFirst(); if let x = v as? T { out.append(x) }; queue += v.subviews }; return out }
    func field(_ text: String) -> NSTextField? { all(NSTextField.self).first { $0.isEditable && $0.stringValue == text } }
    func type(_ s: String, into f: NSTextField, enter: Bool = true) async {
        window.makeFirstResponder(f); f.selectText(nil); (f.currentEditor() as? NSTextView)?.insertText(s, replacementRange: NSRange(location: 0, length: (f.stringValue as NSString).length)); await settle()
        if enter { (f.currentEditor() as? NSTextView)?.doCommand(by: #selector(NSResponder.insertNewline(_:))); await settle() }
    }
    /// SwiftUI passes changes on a moment later; waits for them, but not forever.
    func eventually(_ ok: () -> Bool) async -> Bool { for _ in 0..<40 { if ok() { return true }; await settle(50) }; return ok() }
    /// Points count from the top left.
    func click(_ x: Double, _ y: Double) async {
        let p = NSPoint(x: x, y: root.bounds.height - y)
        for t in [NSEvent.EventType.leftMouseDown, .leftMouseUp] { window.sendEvent(NSEvent.mouseEvent(with: t, location: p, modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber, context: nil, eventNumber: 1, clickCount: 1, pressure: 1)!); await settle(30) }
    }
    func close() { window.close() }
}

@MainActor @Suite(.serialized) struct Interaction {
    @Test func typesALength() async throws {
        let b = Bench(); _ = b.add(.countdown(seconds: 300)); b.tools.router.section = .timers
        let s = Stage(LiveToolsWindow(b.tools)); await s.settle(150); defer { s.close() }
        let f = try #require(s.field("5:00")); await s.type("1h 30m", into: f); #expect(await s.eventually { b.ws.timers.items[0].kind == .countdown(seconds: 5400) && f.stringValue == "1:30:00" })
        await s.type("nonsense", into: f); #expect(await s.eventually { f.stringValue == "1:30:00" }); #expect(b.ws.timers.items[0].kind == .countdown(seconds: 5400))
        await s.type("Sermon", into: try #require(s.field("Timer 1")), enter: false); #expect(await s.eventually { b.ws.timers.items[0].name == "Sermon" })
    }
    @Test func writesAMessageWithATimer() async throws {
        let b = Bench(), t = b.add(.countdown(seconds: 60)); b.ws.messages.items = [MessageSpec(name: "M", template: "Hi")]; b.tools.router.section = .messages
        let s = Stage(LiveToolsWindow(b.tools)); await s.settle(150); defer { s.close() }
        let v = try #require(s.all(NSTextView.self).first { $0.string == "Hi" }); v.setSelectedRange(NSRange(location: 2, length: 0)); v.insertText(", {timer: Timer 1} {Name}", replacementRange: v.selectedRange()); await s.settle()
        #expect(await s.eventually { b.ws.messages.items[0].template == "Hi, {timer:\(t.uuidString)} {Name}" }); #expect(v.string == "Hi, {timer: Timer 1} {Name}")
    }
    @Test func fillsInAndShows() async throws {
        let b = Bench(); b.ws.messages.items = [MessageSpec(name: "Car", template: "Car {Plate}")]
        let s = Stage(MessagesPanel(b.tools), CGSize(width: 328, height: 400)); await s.settle(150); defer { s.close() }
        await s.type("A 1", into: try #require(s.field(""))); #expect(await s.eventually { b.live.messages.first?.tokens["Plate"] == "A 1" }) // Return shows it
        await s.click(290, 74); #expect(await s.eventually { b.live.messages.isEmpty }); await s.click(290, 74); #expect(await s.eventually { b.live.messages.count == 1 })
    }
    @Test func runsAMacroByClick() async throws {
        let b = Bench(); var m = MacroSpec(name: "Go"); m.commands = [.stageMessage("go")]; b.ws.macros.items = [m]
        let s = Stage(MacrosPanel(b.tools), CGSize(width: 328, height: 400)); await s.settle(150); defer { s.close() }
        await s.click(50, 80); #expect(await s.eventually { b.live.stageMessage == "go" })
    }
    @Test func startsATimerByClick() async throws {
        let b = Bench(), id = b.add(.countdown(seconds: 60)); let s = Stage(TimersPanel(b.tools), CGSize(width: 328, height: 400)); await s.settle(150); defer { s.close() }
        await s.click(260, 91); #expect(await s.eventually { b.engine.run(id).phase == .running })
    }
    /// The hand movement itself cannot be played back in a window nobody sees: SwiftUI gives gestures nothing there.
    @Test func dragsAProp() {
        let s = ProSize(1920, 1080), f = ProRect(701, 378, 518, 324)
        func move(_ x: Double, _ y: Double) -> ProRect { PropCanvas.dragged(f, by: CGSize(width: x, height: y), resizes: false, on: s) }
        #expect(move(-200, -80.4) == ProRect(501, 298, 518, 324)); #expect(move(10, 0) == f); #expect(move(-690, -370) == ProRect(0, 0, 518, 324)); #expect(move(700, 380) == ProRect(1402, 756, 518, 324)); #expect(move(-900, 0).x == -199)
        #expect(PropCanvas.dragged(f, by: CGSize(width: 40.2, height: -1000), resizes: true, on: s) == ProRect(701, 378, 558, 20))
    }
    @Test func editsAStep() async throws {
        let b = Bench(); var m = MacroSpec(name: "Go"); m.commands = [.clearAll, .stageMessage("go")]; b.ws.macros.items = [m]; b.tools.router.section = .macros
        let s = Stage(LiveToolsWindow(b.tools)); await s.settle(150); defer { s.close() }
        await s.type("stop", into: try #require(s.field("go"))); #expect(await s.eventually { b.ws.macros.items[0].commands == [.clearAll, .stageMessage("stop")] })
    }
    @Test func runsOnTheRealClock() async throws {
        let c = AppContext(workspace: Workspace(root: FileManager.default.temporaryDirectory.appendingPathComponent("amvon-live-\(UUID())"))), t = LiveTools(c), spec = TimerSpec(name: "T", kind: .countdown(seconds: 1))
        c.workspace.timers.items = [spec]; var m = MessageSpec(name: "M", template: "x"); m.autoClearAfter = 0.5; c.workspace.messages.items = [m]
        var seen: [(String, Double)] = []; let clock = SystemClock(), start = clock.uptime, watch = c.live.$timerText.sink { seen.append(($0[spec.id] ?? "", clock.uptime - start)) }
        c.commands.run(.timer(spec.id, .start)); c.commands.run(.message(m.id, tokens: [:])); #expect(c.live.messages.count == 1)
        try await Task.sleep(for: .milliseconds(1300)); withExtendedLifetime((watch, t)) {}
        #expect(c.live.messages.isEmpty); #expect(c.live.timerText[spec.id] == "0:00"); let end = try #require(seen.last { $0.0 == "0:00" }); #expect(end.1 >= 1 && end.1 < 1.25)
        #expect(t.engine.run(spec.id).phase == .finished)
    }
    @Test func keepsPicturesOnce() throws {
        let fm = FileManager.default, a = fm.temporaryDirectory.appendingPathComponent("amvon-\(UUID())"), media = a.appendingPathComponent("Media"), one = a.appendingPathComponent("one/logo.png"), two = a.appendingPathComponent("two/logo.png"); defer { try? fm.removeItem(at: a) }
        for u in [media, one.deletingLastPathComponent(), two.deletingLastPathComponent()] { try fm.createDirectory(at: u, withIntermediateDirectories: true) }; try Data([1]).write(to: one); try Data([2]).write(to: two)
        #expect(Pictures.keep(one, in: media).lastPathComponent == "logo.png"); #expect(Pictures.keep(one, in: media).lastPathComponent == "logo.png"); let k = Pictures.keep(two, in: media); #expect(k.lastPathComponent == "logo 2.png"); #expect(Pictures.keep(k, in: media).lastPathComponent == "logo 2.png"); #expect(try fm.contentsOfDirectory(atPath: media.path).count == 2)
    }
    @Test func readsTimesOfDay() {
        for (s, v) in [("10:00", 36_000.0), ("7:30 pm", 70_200), ("12 am", 0), ("12:15 PM", 44_100), ("19", 68_400), ("24:00", 0), ("23:59:59", 86_399)] { #expect(TimeOfDay.parse(s) == v, "\(s)") }
        for s in ["", "25:00", "10:60", "13 pm", "0 am", "24:01", "ten", "-1:00", "1:2:3:4"] { #expect(TimeOfDay.parse(s) == nil, "\(s)") }
        #expect(TimeOfDay.text(36_000) == "10:00"); #expect(TimeOfDay.text(86_399) == "23:59:59")
    }
    @Test func deletingCleansUp() {
        let b = Bench(), id = b.add(.countdown(seconds: 60)); var m = MacroSpec(name: "Go"); m.commands = [.timer(id, .start), .timer(id, .stop)]; b.ws.macros.items = [m]; b.engine.timer(id, .start)
        let i = Router.Item(section: .timers, id: id.uuidString); #expect(b.tools.uses(i) == 1); #expect(b.tools.name(i) == "Timer 1"); b.tools.duplicate(.timers, id.uuidString); #expect(b.ws.timers.items.map(\.name) == ["Timer 1", "Timer 1 copy"])
        b.tools.delete(i); #expect(b.ws.timers.items.count == 1); #expect(b.tools.settings.config.timerStyles[id.uuidString] == nil); #expect(b.live.timerText[id] == nil); #expect(b.engine.runs.isEmpty)
    }
}
