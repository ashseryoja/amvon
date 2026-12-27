import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import LiveTools

@MainActor @Suite struct Messages {
    func message(_ b: Bench, _ template: String, clear: Double? = nil) -> UUID {
        var m = MessageSpec(name: "Message", template: template); m.autoClearAfter = clear; b.ws.messages.items.append(m); return m.id
    }
    func shown(_ b: Bench, _ i: Int = 0) -> String { LiveValues(b.context).slide(for: b.live.messages[i]).map { RichText.plain($0.elements[0]) } ?? "none" }

    @Test func readsTokens() {
        let id = UUID(), t = "Car {Plate}, row {Row}: {timer:\(id.uuidString)} at {clock} {Plate} {clock:seconds} {clock:date} {unclosed"
        #expect(Template.fields(t) == ["Plate", "Row"]); #expect(Template.timers(t) == [id])
        #expect(Template.parts(t).map(Template.key).joined() == t)
        #expect(Template.parts("").isEmpty); #expect(Template.parts("{}") == [.text("{}")])
    }
    @Test func editsTimersByName() {
        let a = TimerSpec(name: "Break", kind: .countdown(seconds: 1)), b = TimerSpec(name: "Break", kind: .countdown(seconds: 2)), timers = [a, b]
        let stored = "Back in {timer:\(b.id.uuidString)}, {timer:\(a.id.uuidString)} {clock:seconds} {Name}"
        let shown = Template.shown(stored, timers)
        #expect(shown == "Back in {timer: Break 2}, {timer: Break} {clock with seconds} {Name}"); #expect(Template.stored(shown, timers) == stored)
        #expect(Template.stored("{Timer: break}", timers) == "{timer:\(a.id.uuidString)}"); #expect(Template.stored("{timer: nothing}", timers) == "{timer: nothing}")
    }
    @Test func fillsInValuesTimersAndClocks() {
        let b = Bench(), timer = b.add(.countdown(seconds: 90)), id = message(b, "{Name} in {timer:\(timer.uuidString)}, {clock:seconds}")
        #expect(b.run(.message(id, tokens: ["Name": "Break"]))); #expect(shown(b) == "Break in 1:30, \(Template.seconds.string(from: b.clock.now))")
        _ = b.run(.timer(timer, .start)); b.pass(1); #expect(shown(b) == "Break in 1:29, \(Template.seconds.string(from: b.clock.now))")
    }
    @Test func neverShowsAnEmptyToken() {
        let b = Bench(), id = message(b, "Car {Plate} {Row}")
        _ = b.run(.message(id, tokens: [:])); #expect(shown(b) == "Car  ")
        var o = b.tools.settings.options(id); o.values = ["Plate": "A 1"]; b.tools.settings.setOptions(o, for: id)
        _ = b.run(.message(id, tokens: ["Row": "5"])); #expect(shown(b) == "Car A 1 5"); #expect(b.live.messages.count == 1)
    }
    @Test func startsItsTimers() {
        let b = Bench(), timer = b.add(.countdown(seconds: 90)), id = message(b, "{timer:\(timer.uuidString)}")
        _ = b.run(.message(id, tokens: [:])); #expect(b.engine.run(timer).phase == .idle)
        b.tools.settings.setOptions(MessageOptions(startsTimers: true), for: id); _ = b.run(.message(id, tokens: [:])); #expect(b.engine.run(timer).phase == .running)
    }
    @Test func clearsByItself() {
        let b = Bench(), short = message(b, "A", clear: 10), long = message(b, "B", clear: 20), stays = message(b, "C")
        for id in [short, long, stays] { _ = b.run(.message(id, tokens: [:])) }
        #expect(b.live.messages.map(\.id) == [short, long, stays])
        b.pass(9.9); #expect(b.live.messages.count == 3); b.pass(0.1); #expect(b.live.messages.map(\.id) == [long, stays])
        b.pass(3600); #expect(b.live.messages.map(\.id) == [stays]); #expect(b.engine.deadlines.isEmpty)
    }
    @Test func showingAgainStartsTheTimeAgain() {
        let b = Bench(), id = message(b, "A", clear: 10)
        _ = b.run(.message(id, tokens: [:])); b.pass(8); _ = b.run(.message(id, tokens: [:])); b.pass(8); #expect(b.live.messages.count == 1); b.pass(2); #expect(b.live.messages.isEmpty)
        // Hiding by hand and showing again does the same, also when another module writes to the live state.
        _ = b.run(.message(id, tokens: [:])); b.pass(8); _ = b.run(.hideMessage(id)); b.pass(1); b.live.messages.append(LiveMessage(id: id)); b.pass(8); #expect(b.live.messages.count == 1); b.pass(2); #expect(b.live.messages.isEmpty)
    }
    @Test func updatingTheClockKeepsTheDeadline() {
        let b = Bench(), id = message(b, "{clock:seconds}", clear: 5)
        _ = b.run(.message(id, tokens: [:])); for _ in 0..<4 { b.pass(1) }; #expect(b.live.messages.count == 1); b.pass(1); #expect(b.live.messages.isEmpty)
    }
    @Test func deletedOrUnknownMessagesLeave() {
        let b = Bench(), id = message(b, "A")
        _ = b.run(.message(id, tokens: [:])); b.ws.messages.items = []; b.engine.update(); #expect(b.live.messages.isEmpty)
        _ = b.run(.message(UUID(), tokens: [:])); #expect(b.live.messages.isEmpty); #expect(b.tools.problems.items.count == 1)
    }
}

@MainActor @Suite struct Props {
    func prop(_ b: Bench, clear: Double? = nil) -> UUID {
        var p = PropSpec(name: "Prop", slide: PropArt.text("Hello", on: ProSize(1920, 1080)).raw.encoded()); p.autoClearAfter = clear; b.ws.props.items.append(p); return p.id
    }
    @Test func severalAtOnceAndOneAtATime() {
        let b = Bench(), x = prop(b), y = prop(b)
        _ = b.run(.prop(x, on: true)); _ = b.run(.prop(y, on: true)); _ = b.run(.prop(x, on: true)); #expect(b.live.props == [x, y])
        _ = b.run(.prop(x, on: false)); #expect(b.live.props == [y])
        b.tools.settings.config.onePropAtATime = true; _ = b.run(.prop(x, on: true)); #expect(b.live.props == [x])
        b.live.clear(.props); #expect(b.live.props.isEmpty); _ = b.run(.prop(UUID(), on: true)); #expect(b.live.props.isEmpty)
    }
    @Test func clearsByItself() {
        let b = Bench(), x = prop(b, clear: 5), y = prop(b)
        _ = b.run(.prop(x, on: true)); _ = b.run(.prop(y, on: true)); b.pass(4); _ = b.run(.prop(x, on: true)); b.pass(4); #expect(b.live.props == [x, y]); b.pass(1); #expect(b.live.props == [y])
    }
    @Test func textKeepsItsStyleAndDraws() throws {
        var s = PropArt.text("One", on: ProSize(1920, 1080)), e = s.elements[0]
        PropArt.setFont(&e, family: "Georgia", size: 90, bold: true); PropArt.setColor(&e, ProColor(1, 0, 0)); PropArt.setAlignment(&e, .left)
        PropArt.setText(&e, ""); PropArt.setText(&e, "Two\nlines")
        let st = PropArt.style(e)
        #expect(RichText.plain(e) == "Two\nlines"); #expect(st.family == "Georgia"); #expect(st.size == 90); #expect(st.bold); #expect(st.color == ProColor(1, 0, 0)); #expect(st.alignment == .left)
        #expect(e.fontName == "Georgia-Bold"); #expect(e.fontSize == 90); #expect(e.alignment == .left)
        s.elements = [e]; let again = PropArt.slide(s.raw.encoded()); #expect(again == s)
        let img = try #require(SlideRenderer().image(again, pixels: CGSize(width: 192, height: 108)))
        #expect(!again.drawsBackground); #expect(NSBitmapImageRep(cgImage: img).colorAt(x: 0, y: 0)?.alphaComponent == 0)
    }
    @Test func placesAndShapes() {
        let size = ProSize(1920, 1080)
        for k in PropArt.Shape.allCases { #expect(PropArt.shapeKind(PropArt.shape(k, on: size).elements[0]) == k) }
        let e = PropArt.shape(.ellipse, on: size).elements[0], w = e.frame.width, h = e.frame.height
        #expect(PropArt.place(e, .topLeading, on: size).frame == ProRect(54, 54, w, h)); #expect(PropArt.place(e, .bottomTrailing, on: size).frame == ProRect(1920 - w - 54, 1080 - h - 54, w, h)); #expect(PropArt.place(e, .center, on: size).frame.x == ((1920 - w) / 2).rounded())
    }
    @Test func picturesKeepProportions() throws {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-\(UUID()).png")
        let ctx = CGContext(data: nil, width: 400, height: 100, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        ctx.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1)); ctx.fill(CGRect(x: 0, y: 0, width: 400, height: 100))
        try NSBitmapImageRep(cgImage: ctx.makeImage()!).representation(using: .png, properties: [:])!.write(to: url); defer { try? FileManager.default.removeItem(at: url) }
        let s = try #require(PropArt.image(url, on: ProSize(1920, 1080))), f = s.elements[0].frame
        #expect(f.width == 400); #expect(f.height == 100); #expect(s.elements[0].fillMedia?.url == url); #expect(PropArt.image(URL(fileURLWithPath: "/nothing.png"), on: ProSize(1920, 1080)) == nil)
    }
    @Test func copiesASlideWithoutItsBackground() {
        var s = PropArt.text("Song", on: ProSize(1920, 1080)); s.drawsBackground = true; s.notesRTF = Data([1])
        let c = PropArt.copy(s, withBackground: false); #expect(!c.drawsBackground); #expect(c.notesRTF == nil); #expect(c.elements == s.elements); #expect(c.id != s.id); #expect(PropArt.copy(s, withBackground: true).drawsBackground)
    }
    @Test func linksToTimersAndClock() {
        let b = Bench(), id = b.add(.countdown(seconds: 90)); var e = PropArt.text("x", on: ProSize(1920, 1080)).elements[0]
        PropArt.setLink(&e, .timer(id), timers: b.ws.timers.items); #expect(PropArt.link(e, timers: b.ws.timers.items) == .timer(id)); #expect(LiveValues(b.context).text(e)?.string == "1:30")
        PropArt.setLink(&e, .clock, timers: []); #expect(PropArt.link(e, timers: []) == .clock); #expect(e.raw.messages(6).count == 1)
        PropArt.setLink(&e, .none, timers: []); #expect(PropArt.link(e, timers: []) == .none); #expect(LiveValues(b.context).text(e) == nil)
    }
}

@MainActor @Suite struct StageMessage {
    @Test func showsRemembersAndClears() {
        let b = Bench()
        _ = b.run(.stageMessage("  Two minutes ")); #expect(b.live.stageMessage == "Two minutes"); #expect(b.engine.stage == "Two minutes")
        _ = b.run(.stageMessage("Louder")); _ = b.run(.stageMessage("Two minutes")); #expect(b.tools.settings.config.stageNotes.map(\.text) == ["Two minutes", "Louder"])
        _ = b.run(.stageMessage("")); #expect(b.live.stageMessage == ""); #expect(b.engine.stage == ""); #expect(b.tools.settings.config.stageNotes.count == 2)
    }
    @Test func keepsPinnedAndLimitsRecent() {
        let b = Bench(); _ = b.run(.stageMessage("Keep")); b.tools.settings.config.stageNotes[0].isPinned = true
        for i in 0..<40 { _ = b.run(.stageMessage("Note \(i)")) }
        #expect(b.tools.settings.config.stageNotes.count == 21); #expect(b.tools.settings.config.stageNotes.contains { $0.text == "Keep" })
    }
    @Test func flashesAndEndsVisible() {
        let b = Bench(); b.engine.showStage("Stop", flash: true); var seen: [String] = []
        for _ in 0..<10 { b.pass(0.3); seen.append(b.live.stageMessage) }
        #expect(seen == ["", "Stop", "", "Stop", "", "Stop", "Stop", "Stop", "Stop", "Stop"]); #expect(!b.engine.isFlashing)
        b.engine.flashStage(); b.pass(0.3); #expect(b.live.stageMessage == ""); #expect(b.engine.stage == "Stop"); _ = b.run(.stageMessage("")); b.pass(0.3); #expect(b.live.stageMessage == "")
    }
    @Test func clearsByItselfAndFollowsOthers() {
        let b = Bench(); b.tools.settings.config.defaults.stageAutoClear = 5; _ = b.run(.stageMessage("Soon")); b.pass(4.9); #expect(b.live.stageMessage == "Soon"); b.pass(0.1); #expect(b.live.stageMessage == "")
        b.live.stageMessage = "From the phone"; #expect(b.engine.stage == "From the phone"); b.pass(60); #expect(b.live.stageMessage == "From the phone")
    }
}
