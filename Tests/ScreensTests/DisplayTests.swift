import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Screens

@MainActor private func setUp(_ displays: [DisplayInfo] = [.built, .projector], occupied: Set<UInt32> = [1], answer: OutputController.CoverAnswer? = nil) -> (c: AppContext, displays: FakeDisplays, windows: FakePresenter, outputs: OutputController, asked: Counter) {
    let c = temporaryContext(), d = FakeDisplays(displays), w = FakePresenter(), n = Counter()
    let o = OutputController(c, source: d, presenter: w, occupied: { occupied }, ask: { _, _, done in n.value += 1; if let answer { done(answer) } })
    return (c, d, w, o, n)
}
private final class Counter { var value = 0 }

@Suite @MainActor struct Displays {
    @Test func windowsFollowTheSwitch() {
        let (c, _, w, o, _) = setUp()
        c.workspace.screens.items[0].outputs[0].assign(.projector); o.apply()
        #expect(w.open.isEmpty && !o.isKeepingAwake)
        c.live.audienceEnabled = true; o.apply()
        #expect(w.open.count == 1 && o.isKeepingAwake)
        guard case .display(let d, let frame) = w.open[0].item.place else { Issue.record("not on a display"); return }
        #expect(d.id == 2 && frame == DisplayInfo.projector.frame)
        o.apply(); #expect(w.windows.count == 1) // nothing changed, nothing reopened
        c.live.audienceEnabled = false; o.apply()
        #expect(w.open.isEmpty && !o.isKeepingAwake)
    }
    @Test func replugging() {
        let (c, d, w, o, _) = setUp()
        c.workspace.screens.items[0].outputs[0].assign(.projector); c.live.audienceEnabled = true; o.apply()
        d.displays = [.built]
        #expect(w.open.isEmpty && c.live.audienceEnabled, "stays switched on, so it can come back by itself")
        #expect(o.plan.problems.map(\.kind) == [.disconnected("Projector")])
        var again = DisplayInfo.projector; again.id = 77; again.frame.origin.x = -1920 // another number, another place, the same projector
        d.displays = [.built, again]
        #expect(w.open.count == 1)
        guard case .display(let now, let frame) = w.open[0].item.place else { return }
        #expect(now.id == 77 && frame.minX == -1920)
    }
    @Test func twoAlikeDisplaysAreToldApart() {
        var a = DisplayInfo.projector, b = a; a.id = 5; a.uuid = "L"; b.id = 6; b.uuid = "R"
        var t = OutputTarget(); t.assign(b)
        a.id = 6; b.id = 5 // the system swapped the numbers
        #expect(t.display(in: [a, b])?.uuid == "R")
        t.displayUUID = nil // imported, only the name is known: two candidates are no answer
        t.kind = .display(id: 99, name: "Projector")
        #expect(t.display(in: [a, b]) == nil && t.display(in: [a])?.uuid == "L")
    }
    @Test func operatorDisplayIsNeverCoveredWithoutAYes() {
        let quiet = setUp()
        quiet.c.workspace.screens.items[0].outputs[0].assign(.built); quiet.c.live.audienceEnabled = true; quiet.outputs.apply(); quiet.outputs.apply()
        #expect(quiet.windows.open.isEmpty && quiet.asked.value == 1, "asked once, and nothing opened while waiting")
        let no = setUp(answer: .keepFree)
        no.c.workspace.screens.items[0].outputs[0].assign(.built); no.c.live.audienceEnabled = true; no.outputs.apply()
        #expect(no.windows.open.isEmpty && !no.c.live.audienceEnabled)
        let yes = setUp(answer: .cover)
        yes.c.workspace.screens.items[0].outputs[0].assign(.built); yes.c.live.audienceEnabled = true; yes.outputs.apply()
        #expect(yes.windows.open.count == 1)
        let window = setUp(answer: .window)
        window.c.workspace.screens.items[0].outputs[0].assign(.built); window.c.live.audienceEnabled = true; window.outputs.apply()
        #expect(window.windows.open.map(\.item.place) == [.window] && window.c.workspace.screens.items[0].outputs[0].kind == .window)
    }
    @Test func aYesLastsUntilOutputsAreOff() async throws {
        let (c, _, w, o, n) = setUp(answer: .cover)
        c.workspace.screens.items[0].outputs[0].assign(.built); c.live.audienceEnabled = true; o.apply(); o.apply()
        #expect(n.value == 1)
        c.live.audienceEnabled = false; o.apply(); c.live.audienceEnabled = true; o.apply()
        #expect(n.value == 2 && w.open.count == 1)
    }
    @Test func escapeTurnsEverythingOff() throws {
        let (c, _, w, o, _) = setUp()
        c.workspace.screens.items[0].outputs[0].assign(.projector); c.workspace.screens.items[1].outputs[0].kind = .window
        c.live.audienceEnabled = true; c.live.stageEnabled = true; o.apply()
        #expect(w.open.count == 2)
        let escape = try #require(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0, windowNumber: 0, context: nil, characters: "\u{1b}", charactersIgnoringModifiers: "\u{1b}", isARepeat: false, keyCode: 53))
        #expect(w.open[0].key(escape))
        #expect(w.open.isEmpty && !c.live.audienceEnabled && !c.live.stageEnabled)
    }
    @Test func closingTheLastWindowSwitchesOff() {
        let (c, _, w, o, _) = setUp()
        c.workspace.screens.items[0].outputs[0].kind = .window; c.live.audienceEnabled = true; o.apply()
        w.open[0].userClose()
        #expect(!c.live.audienceEnabled)
        o.apply(); c.live.audienceEnabled = true; o.apply()
        #expect(w.windows.count == 2, "it opens again next time")
    }
    @Test func nothingAssignedLeadsToTheSetup() {
        let (c, _, w, o, _) = setUp(); var opened = 0; o.needsSetup = { opened += 1 }
        c.live.audienceEnabled = true; o.apply()
        #expect(opened == 1 && w.open.isEmpty && !c.live.audienceEnabled)
    }
    @Test func signalsNeedALibraryAndANameOfTheirOwn() {
        var s = ScreenSpec(name: "A"); s.outputs[0].kind = .ndi(name: "x"); var t = s; t.id = UUID(); t.name = "B"; var old = ScreenSpec(name: "C"); old.outputs[0].kind = .syphon(name: "y")
        let p = OutputPlan.make([s, t, old], displays: [], audience: true, stage: false, ndi: true)
        #expect(p.items.map(\.place) == [.ndi] && p.problems.map(\.kind) == [.sameName("A"), .needsSDK("Syphon")])
        #expect(OutputPlan.make([s], displays: [], audience: true, stage: false, ndi: false).problems.map(\.kind) == [.needsNDI])
        #expect(OutputPlan.make([s], displays: [], audience: false, stage: false, ndi: true).items.isEmpty, "a signal goes on and off with its screen")
    }
    @Test func gridAndBlendCoverTheWholeScreen() {
        var s = ScreenSpec(name: "Wall"); s.rearrange(.grid(rows: 2, columns: 3))
        #expect(s.outputs.count == 6 && s.size == ProSize(5760, 2160))
        #expect(s.regions[4].region == CGRect(x: 1.0 / 3, y: 0.5, width: 1.0 / 3, height: 0.5))
        s.rearrange(.single); #expect(s.size == ProSize(1920, 1080) && s.regions.count == 1 && s.outputs.count == 6, "other outputs stay set up")
        s.rearrange(.edgeBlend(overlap: 0.25)); s.outputs = Array(s.outputs.prefix(3)); s.fill(ProSize(1920, 1080))
        #expect(s.size.width == 4800) // 3 × 1920 less 2 × 480
        let r = s.regions
        #expect(near(r[0].region.maxX - r[1].region.minX, r[0].region.width * 0.25, 1e-9) && near(r[2].region.maxX, 1, 1e-9))
        #expect(r[0].blend == .init(left: 0, right: 0.25) && r[1].blend == .init(left: 0.25, right: 0.25))
    }
    @Test func partsOfADisplayCountFromTheTop() {
        var t = OutputTarget(); t.frame = ProRect(0.5, 0, 0.5, 0.5)
        #expect(t.area(on: CGRect(x: 100, y: 0, width: 1000, height: 800)) == CGRect(x: 600, y: 400, width: 500, height: 400))
    }
    @Test func twoOutputsOnOnePlaceAreReported() {
        var a = ScreenSpec(name: "A"), b = ScreenSpec(name: "B"); a.outputs[0].assign(.projector); b.outputs[0].assign(.projector)
        #expect(OutputPlan.make([a, b], displays: [.projector], audience: true, stage: true).problems.map(\.kind) == [.taken("A")])
    }
    @Test func patternsReachTheWindow() {
        let (c, _, w, o, _) = setUp(); let id = c.workspace.screens.items[0].id
        c.workspace.screens.items[0].outputs[0].kind = .window; o.setPattern(.bars, on: id); c.live.audienceEnabled = true; o.apply()
        #expect(w.open[0].pattern == .bars)
        o.setPattern(nil, on: id); #expect(w.open[0].pattern == nil)
    }
    @Test func everyPatternDraws() throws {
        for p in TestPattern.allCases { let i = try #require(p.image(ProSize(1920, 1080), name: "A")); #expect(i.width == 1920 && i.height == 1080, "\(p)") }
        let c = Pixels(try #require(TestPattern.red.image(ProSize(64, 36), name: ""))).at(960, 540); #expect(c.r > 0.95 && c.g < 0.05)
    }
}
