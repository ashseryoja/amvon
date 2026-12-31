import AppKit
import SwiftUI
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import LiveTools

/// Timers, props and macros as lists: their order, their collections, and taking back what was changed.
@MainActor @Suite(.serialized) struct Lists {
    /// A step of undo ends when the loop of the app comes round, and it does that only while something waits in it.
    private func settle(_ b: Bench) { for _ in 0..<100 { Timer.scheduledTimer(withTimeInterval: 0.001, repeats: false) { _ in }; RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.01)); if b.context.undo.lists.groupingLevel == 0 { return } } }
    private func macro(_ n: String, _ c: String = "Default") -> MacroSpec { var m = MacroSpec(name: n); m.id = n; m.collection = c; return m }

    @Test func whatIsDeletedComesBackWithAllThatBelongsToIt() throws {
        let b = Bench(), id = b.add(.countdown(seconds: 60)), style = b.tools.settings.config.timerStyles[id.uuidString]; b.ws.macros.items = [macro("A")]; b.tools.settings.config.macroShortcuts["A"] = KeyShortcut(0, .command); settle(b)
        b.tools.delete(.init(section: .timers, id: id.uuidString)); settle(b); #expect(b.ws.timers.items.isEmpty && b.tools.settings.config.timerStyles.isEmpty)
        b.tools.delete(.init(section: .macros, id: "A")); settle(b); #expect(b.ws.macros.items.isEmpty && b.tools.settings.config.macroShortcuts.isEmpty)
        let n = try #require(b.context.ui.notices.current); #expect(n.text == "Deleted “A”."); n.action?(); settle(b)
        #expect(b.ws.macros.items.map(\.name) == ["A"] && b.tools.settings.config.macroShortcuts["A"] != nil)
        b.context.undo.undo(with: nil); #expect(b.ws.timers.items.map(\.id) == [id] && b.tools.settings.config.timerStyles[id.uuidString] == style)
    }
    @Test func addingAndCopyingAreTakenBack() {
        let b = Bench(), id = b.tools.addTimer(); settle(b); b.tools.duplicate(.timers, id.uuidString); settle(b); b.tools.duplicate(.timers, id.uuidString); settle(b); #expect(b.ws.timers.items.map(\.name) == ["Timer", "Timer copy 2", "Timer copy"])
        for n in [2, 1, 0] { b.context.undo.undo(with: nil); #expect(b.ws.timers.items.count == n) }
    }
    @Test func itemsGoAnywhereAlsoLast() {
        let b = Bench(); b.ws.macros.items = ["A", "B", "C"].map { macro($0) }; settle(b)
        b.tools.move(.macros, "A", before: nil); settle(b); #expect(b.ws.macros.names == ["B", "C", "A"])
        b.tools.move(.macros, "A", before: "C", into: "Other"); settle(b); #expect(b.ws.macros.names == ["B", "A", "C"] && b.ws.macros.items[1].collection == "Other")
        b.context.undo.undo(with: nil); #expect(b.ws.macros.names == ["B", "C", "A"] && b.ws.macros.items[2].collection == "Default")
    }
    @Test func collectionsAreRenamedOrderedAndRemoved() {
        let b = Bench(); b.ws.macros.items = [macro("A", "One"), macro("B", "Two"), macro("C", "Three")]; settle(b); let t = b.tools
        #expect(t.collections(.macros) == ["One", "Two", "Three"] && t.collections(.timers) == [""])
        t.raiseCollection(.macros, "Three"); settle(b); #expect(t.collections(.macros) == ["One", "Three", "Two"])
        t.renameCollection(.macros, "Two", to: "Second"); settle(b); #expect(t.collections(.macros) == ["One", "Three", "Second"] && b.ws.macros.items[1].collection == "Second")
        #expect(t.neighbour(of: "One", .macros) == "Three" && t.neighbour(of: "Second", .macros) == "Three")
        t.removeCollection(.macros, "Second"); settle(b); #expect(t.collections(.macros) == ["One", "Three"] && b.ws.macros.items[1].collection == "Three", "nothing is lost with it")
        b.context.undo.undo(with: nil); #expect(t.collections(.macros) == ["One", "Three", "Second"] && b.ws.macros.items[1].collection == "Second")
        t.renameCollection(.macros, "One", to: "Three"); #expect(t.collections(.macros) == ["Three", "Second"], "a name that exists joins both")
    }
    @Test func theLookOfTimersIsTakenBack() {
        let b = Bench(), s = b.tools.settings, look = s.config.timerLook, length = s.binding(\.timerLook.transition.duration, "Change timer look"); settle(b)
        for v in [1.0, 2, 3] { length.wrappedValue = v; settle(b) }; b.context.undo.undo(with: nil); #expect(s.config.timerLook == look)
        b.context.undo.redo(with: nil); #expect(s.config.timerLook.transition.duration == 3); settle(b)
        b.context.undo.step { s.edit("Start the timer look over", \.timerLook, to: TimerLook()) }; settle(b); b.context.undo.undo(with: nil); #expect(s.config.timerLook.transition.duration == 3)
    }
    /// The text field in the window has an undo of its own, which must not mix with that of the lists.
    @Test func aTypedNameIsOneStep() async throws {
        let b = Bench(); _ = b.add(.countdown(seconds: 300)); b.context.undo.lists.removeAllActions()
        let s = Stage(LiveToolsWindow(b.tools)); await s.settle(150); defer { s.close() }; #expect(s.window.delegate?.windowWillReturnUndoManager?(s.window) === b.context.undo.lists, "⌘Z in this window takes back the lists")
        let f = try #require(s.field("Timer 1")); s.window.makeFirstResponder(f); f.selectText(nil)
        for (n, c) in "Sermon".enumerated() { (f.currentEditor() as? NSTextView)?.insertText(String(c), replacementRange: n == 0 ? NSRange(location: 0, length: 7) : NSRange(location: NSNotFound, length: 0)); await s.settle(20) }
        s.window.makeFirstResponder(nil); #expect(await s.eventually { b.ws.timers.items[0].name == "Sermon" })
        s.window.makeFirstResponder(f); f.selectText(nil); (f.currentEditor() as? NSTextView)?.insertText("", replacementRange: NSRange(location: 0, length: 6)); s.window.makeFirstResponder(nil); await s.settle(); #expect(b.ws.timers.items[0].name == "Sermon", "a timer always has a name")
        b.context.undo.undo(with: nil); #expect(b.ws.timers.items[0].name == "Timer 1"); #expect(!b.context.undo.lists.canUndo, "and nothing is left behind by the field"); #expect(await s.eventually { s.field("Timer 1") != nil })
    }
    @Test func stepsAreTakenBackOneByOne() async throws {
        let b = Bench(); var m = macro("Go"); m.commands = [.clearAll, .nextSlide]; b.ws.macros.items = [m]; settle(b)
        let binding = b.ws.macros.binding(m, "Change macro", b.context.undo); b.context.undo.step { binding.wrappedValue.commands.removeFirst() }; settle(b); b.context.undo.step { binding.wrappedValue.commands.removeFirst() }; settle(b)
        #expect(b.ws.macros.items[0].commands.isEmpty); b.context.undo.undo(with: nil); #expect(b.ws.macros.items[0].commands == [.nextSlide]); b.context.undo.undo(with: nil); #expect(b.ws.macros.items[0].commands == [.clearAll, .nextSlide])
    }
    /// The number of a slide is its place in the running order that is in use, not the one saved in the file.
    @Test func slidesAreNumberedAsTheyRun() throws {
        let b = Bench(), d = try b.context.documents.create(named: "Song", in: b.ws.libraries[0]), cue = ProCue.blank(size: ProSize(1920, 1080)); var chorus = ProGroup(name: "Chorus", color: .white); chorus.cueIDs = [cue.id]; let short = ProArrangement(name: "Short", groupIDs: [chorus.id])
        d.edit("Add") { $0.cues.append(cue); $0.groups.append(chorus); $0.arrangements = [short] }; b.context.documents.current = d; b.context.documents.selectedCues = []
        #expect(CommandKind.slide.make(b.context) == .slide(presentation: d.url.path, cue: d.content.cues[0].id))
        d.arrangement = short.id; #expect(CommandKind.slide.make(b.context) == .slide(presentation: d.url.path, cue: cue.id))
    }
}
