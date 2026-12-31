import AppKit
import DragRig
import SwiftUI
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import Automation

/// The timeline and the calendar as they are used: with clicks, keys and ⌘Z.
@Suite(.serialized) @MainActor struct AutomationWindows {
    private func model() throws -> (AutomationModel, PresentationDocument) { let c = temporaryContext(), d = try sample(c, (1...6).map { "Line \($0)" }); return (AutomationModel(c), d) }

    // MARK: Timeline
    private func strip(_ r: InputRig) throws -> NSScrollView { try #require(r.all(NSScrollView.self).first { $0.documentView.map { $0.frame.width > 500 && $0.frame.height < 200 } ?? false }) }
    @Test func aClickInTheListChoosesACueAndTheKeysGoOn() async throws {
        let (m, d) = try model(), p = m.player; p.usesTimer = false; p.open(d.url); let cues = [1.0, 2, 3].map { TimelineCue(time: $0, command: .nextSlide) }; p.edit("Fill") { $0.cues = cues }
        let keys = ListKeys(); final class Box: ObservableObject { @Published var choice = CueChoice() }; let box = Box()
        struct Page: View { let m: AutomationModel, keys: ListKeys; @ObservedObject var player: TimelinePlayer; @ObservedObject var box: Box; var body: some View { CueList(context: m.context, player: player, timeline: player.timeline!, keys: keys, choice: $box.choice).background(WindowUndo { player.undo.lists }) } }
        let r = InputRig(Page(m: m, keys: keys, player: p, box: box), CGSize(width: 700, height: 400)); defer { r.close() }; await r.rest(200)
        await r.click(300, 30); #expect(box.choice.ids == [cues[0].id] && keys.hasThem && r.window.attachedSheet == nil)
        await r.key(125); #expect(box.choice.ids == [cues[1].id]); await r.key(125, "", .shift); #expect(box.choice.ids == [cues[1].id, cues[2].id])
        await r.key(51); #expect(p.timeline?.cues.map(\.id) == [cues[0].id] && box.choice.ids == [cues[0].id]); #expect(m.context.ui.notices.current?.text == "Deleted 2 cues.")
        r.undo(); await r.rest(); #expect(p.timeline?.cues == cues && !d.undo.canUndo == !d.undo.canUndo); m.context.ui.notices.current = nil
    }
    @Test func choosingCues() {
        let a = (0..<5).map { _ in UUID() }; var c = CueChoice(); c.step(1, extends: false, in: a); #expect(c.ids == [a[0]]); c.clear(); c.step(-1, extends: false, in: a); #expect(c.ids == [a[4]])
        c.choose(a[1]); c.extend(to: a[3], in: a); #expect(c.ids == Set(a[1...3])); c.extend(to: a[0], in: a); #expect(c.ids == Set(a[0...1]), "the range turns around where it began"); c.toggle(a[4]); #expect(c.ids == Set([a[0], a[1], a[4]])); c.toggle(a[0]); #expect(c.count == 2)
        c.chooseAll(a); #expect(c.count == 5); c.step(1, extends: false, in: a); #expect(c.ids == [a[4]]); c.step(1, extends: false, in: []); #expect(c.ids == [a[4]])
    }
    @Test func theStripFollowsAndZoomsAroundItsMiddle() async throws {
        #expect(StripMath.following(900, from: 895, visible: 0...800) == nil, "scrolled away to somewhere else: stays"); #expect(StripMath.following(801, from: 799, visible: 0...800) == 721); #expect(StripMath.following(2000, from: nil, visible: 0...800) == 1920); #expect(StripMath.following(5, from: nil, visible: 700...1500) == 0)
        #expect(StripMath.keepingMiddle(of: 100...300, from: 10, to: 20) == 300); #expect(StripMath.keepingMiddle(of: 0...200, from: 20, to: 10) == 0); #expect(StripMath.zoomed(10, by: 2, fitting: 8) == 20 && StripMath.zoomed(10, by: 0.5, fitting: 8) == 0 && StripMath.zoomed(300, by: 2, fitting: 8) == StripMath.largest)
        let (m, d) = try model(), p = m.player; var now = Date(timeIntervalSince1970: 1e9); p.usesTimer = false; p.now = { now }; p.open(d.url); p.edit("Fill") { $0.cues = [0.0, 60, 118].map { TimelineCue(time: $0, command: .previousSlide) } }
        let r = InputRig(TimelineWindow(m), CGSize(width: 1000, height: 640)); defer { r.close(); p.pause() }; await r.rest(250)
        let strip = try strip(r), fits = strip.documentView!.frame.width
        for _ in 0..<4 { await r.key(24, "=", .command) }; await r.rest(100); let wide = strip.documentView!.frame.width; #expect(wide > fits * 6); #expect(abs(strip.contentView.bounds.midX / wide - 0.5) < 0.02, "the middle stays: \(strip.contentView.bounds.midX / wide)")
        p.seek(0); await r.rest(); #expect(strip.contentView.bounds.minX == 0, "back to the beginning shows the beginning")
        p.play(); for _ in 0..<60 { now += 0.5; p.tick(); if p.position > 24 { break } }; await r.rest(100); let x = p.position * wide / p.span; #expect(strip.contentView.bounds.minX > 0 && strip.contentView.bounds.minX < x && strip.contentView.bounds.maxX > x, "\(x) in \(strip.contentView.bounds)")
        for _ in 0..<4 { await r.key(27, "-", .command) }; #expect(strip.documentView!.frame.width <= fits + 1)
    }
    /// The strip itself: a cue is dragged with its new time beside it, the ruler goes past the end, Space plays.
    @Test func cuesAreDraggedAndTheRulerGoesPastTheEnd() async throws {
        let (m, d) = try model(), p = m.player; p.usesTimer = false; p.open(d.url); let song = d.undo.canUndo; p.edit("Fill") { $0.cues = [TimelineCue(time: 0, command: .clearAll), TimelineCue(time: 4, command: .nextSlide)] }
        let r = InputRig(TimelineWindow(m), CGSize(width: 1000, height: 640)); defer { r.close(); p.pause() }; await r.rest(250)
        let area = try strip(r), f = area.convert(area.bounds, to: nil), top = 640 - f.maxY, k = f.width / p.span; #expect(p.span == 10 && f.minX == 84)
        await r.click(84 + 9 * k, top + 12); #expect(abs(p.position - 9) < 0.1, "stopped, it goes where it is put: \(p.position)")
        await r.drag(from: CGPoint(x: 84 + 4 * k + 20, y: top + 26 + 44 + 20), to: CGPoint(x: 84 + 6 * k + 20, y: top + 26 + 44 + 20)); #expect(abs((p.timeline?.cues.last?.time ?? 0) - 6) < 0.05, "\(p.timeline?.cues.last?.time ?? 0)")
        r.undo(); await r.rest(); #expect(p.timeline?.cues.last?.time == 4); await r.key(49, " "); #expect(p.isPlaying && p.position < 1, "Space plays from the beginning, also when the keys are in the list"); await r.key(49, " "); #expect(!p.isPlaying); #expect(d.undo.canUndo == song)
    }

    // MARK: Calendar
    @Test func eventsAreTakenBack() async throws {
        let (m, d) = try model(), s = m.scheduler, monday = Date().addingTimeInterval(86400), songs = d.undo.canUndo
        let all = ["Doors", "", "End"].map { ScheduledEvent(name: $0, when: .once(monday), command: .clearAll) }; s.store.items = all
        let r = InputRig(CalendarWindow(m), CGSize(width: 1000, height: 640)); defer { r.close() }; await r.rest(250)
        await r.click(120, 40); await r.key(125); await r.key(51); #expect(s.store.items.map(\.name) == ["Doors", "End"]); #expect(m.context.ui.notices.current?.text == "Deleted “Clear everything”.")
        await r.key(51); #expect(s.store.items.map(\.name) == ["Doors"], "the next one is chosen"); r.undo(); await r.rest(); r.undo(); await r.rest(); #expect(s.store.items.map(\.id) == all.map(\.id)); #expect(d.undo.canUndo == songs)
        let copy = try #require(m.events.duplicate(all[1].id)); #expect(m.events[copy]?.name == ""); m.events.delete(copy); m.context.ui.notices.current = nil
    }
    @Test func undoNeverRunsAnEventTwiceOrLate() async throws {
        let c = temporaryContext(), s = Scheduler(c.workspace.list("schedule"), limit: 300), hub = UndoHub(), events = EditedList(s.store, "event", hub); var ran = 0; s.run = { _ in ran += 1; return true }
        let start = Date(); let id = events.add(ScheduledEvent(name: "Start", when: .once(start.addingTimeInterval(60)), command: .clearAll)); s.check(start); hub.lists.endEvent()
        events.rename(id, "Begin"); s.check(start.addingTimeInterval(61)); #expect(ran == 1 && s.store.items[0].isOn == false)
        hub.undoLists(); hub.lists.endEvent(); #expect(s.store.items[0].name == "Start"); s.check(start.addingTimeInterval(62)); #expect(ran == 1, "it ran already"); #expect(s.store.items[0].lastRun != nil)
        // Deleted before its time, brought back after it.
        let other = events.add(ScheduledEvent(name: "Later", when: .once(start.addingTimeInterval(120)), command: .clearAll)); s.check(start.addingTimeInterval(70)); hub.lists.endEvent(); events.delete(other); hub.lists.endEvent(); s.check(start.addingTimeInterval(71)); hub.undoLists(); hub.lists.endEvent(); s.check(start.addingTimeInterval(130)); #expect(ran == 1 && s.store.items.count == 2)
        // The same for one that was off, and for one without an action.
        let third = events.add(ScheduledEvent(name: "Third", when: .once(start.addingTimeInterval(200)), command: nil)); s.check(start.addingTimeInterval(140)); events.change(third) { $0.command = .clearAll }; s.check(start.addingTimeInterval(210)); #expect(ran == 1)
        events.change(third) { $0.when = .once(start.addingTimeInterval(230)) }; s.check(start.addingTimeInterval(220)); s.check(start.addingTimeInterval(231)); #expect(ran == 2, "moved ahead, it runs")
    }

    // MARK: MIDI
    @Test func linesAreTakenBack() throws {
        let (m, _) = try model(), line = MIDIMapping(channel: nil, kind: .note, number: 60, command: .nextSlide); m.midiUndo.step { m.editLines("Add line") { $0.append(line) } }; m.midiUndo.lists.endEvent()
        for n in 61...64 { m.editLines("Change line", as: "\(line.id)") { $0[0].number = n }; m.midiUndo.lists.endEvent() }; #expect(m.midi.settings.mappings[0].number == 64); m.midiUndo.undoLists(); #expect(m.midi.settings.mappings[0].number == 60, "steps at once are one"); m.midiUndo.undoLists(); #expect(m.settings.midi.mappings.isEmpty)
    }
}
