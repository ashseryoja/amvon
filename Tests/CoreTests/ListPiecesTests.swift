import AppKit
import SwiftUI
import Testing
@testable import Core
@testable import Render

/// The shared pieces of every list: undo of what is dragged, names, order, search, and which list has the keys.
@Suite(.serialized) @MainActor struct ListPieces {
    private func settle() { RunLoop.main.run(until: Date().addingTimeInterval(0.01)) }
    /// A step of undo ends when the loop of the app comes round, and it does that only while something waits in it.
    private func settle(_ hub: UndoHub) { for _ in 0..<100 { Timer.scheduledTimer(withTimeInterval: 0.001, repeats: false) { _ in }; settle(); if hub.lists.groupingLevel == 0 { return } } }
    private func hub() -> UndoHub { let h = UndoHub(); h.now = { 0 }; return h }
    private func store() -> Store<Playlist> { Store<Playlist>(FileManager.default.temporaryDirectory.appendingPathComponent("amvon-pieces-\(UUID().uuidString).json")) }
    private func key(_ code: UInt16, _ m: NSEvent.ModifierFlags = [], in w: NSWindow? = nil) -> NSEvent {
        NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: m, timestamp: 0, windowNumber: w?.windowNumber ?? 0, context: nil, characters: "", charactersIgnoringModifiers: "", isARepeat: false, keyCode: code)!
    }

    // MARK: Undo
    @Test func changesWithOneKeyAreOneStep() {
        let s = store(), hub = hub(), a = Playlist(name: "A"), b = Playlist(name: "B"); s.items = [a, b]
        for n in ["A1", "A12", "A123"] { s.edit("Rename", hub, as: "a") { $0[0].name = n }; settle(hub) }
        s.edit("Rename", hub, as: "b") { $0[1].name = "B1" }; settle(hub)
        // The text field where that is typed writes down every letter for itself.
        let field = UndoManager(); for n in ["B2", "B3"] { field.registerUndo(withTarget: field) { _ in }; settle(hub); s.edit("Rename", hub, as: "b") { $0[1].name = n }; settle(hub) }
        hub.undo(with: nil); #expect(s.items.map(\.name) == ["A123", "B"], "another key is another step")
        hub.undo(with: nil); #expect(s.items.map(\.name) == ["A", "B"]); hub.redo(with: nil); #expect(s.items.map(\.name) == ["A123", "B"])
        s.edit("Rename", hub, as: "a") { $0[0].name = "A4" }; settle(hub); hub.undo(with: nil); #expect(s.items[0].name == "A123", "after ⌘Z a new step begins")
        s.edit("Rename", hub, as: "a") { $0[0].name = "A5" }; settle(hub); hub.now = { 2 }; s.edit("Rename", hub, as: "a") { $0[0].name = "A6" }; settle(hub); hub.undo(with: nil); #expect(s.items[0].name == "A5", "after a pause as well")
    }
    @Test func aClickIsAStepOfItsOwn() {
        let s = store(), hub = hub(), a = Playlist(name: "A"); s.items = [a]; let item = s.binding(a, "Rename", hub)
        item.wrappedValue.name = "B"; settle(hub); hub.step { item.wrappedValue.name = "C" }; settle(hub); item.wrappedValue.name = "D"; settle(hub)
        var seen: [String] = []; while hub.undo(with: nil) { settle(hub); seen.append(s.items[0].name) }; #expect(seen == ["C", "B", "A"])
        s.items = []; item.wrappedValue.name = "Z"; #expect(s.items.isEmpty && item.wrappedValue.name == "A", "a deleted item stays deleted")
    }
    @Test func settingsAreTakenBackTheSameWay() {
        let hub = hub(); var v = 1; func set(_ n: Int, _ k: String? = nil) { hub.change("Look", as: k, from: v, to: n) { v = $0 }; settle(hub) }
        set(2, "x"); set(3, "x"); set(3); set(9); hub.undo(with: nil); #expect(v == 3); hub.undo(with: nil); #expect(v == 1); hub.redo(with: nil); #expect(v == 3)
    }
    /// A window without a presentation asks the undo of the lists itself, and the main window still keeps the order.
    @Test func otherWindowsTakeBackToo() {
        let s = store(), hub = hub(), other = UndoManager(); s.items = [Playlist(name: "A")]
        s.edit("One", hub.lists) { $0[0].name = "B" }; settle(hub); hub.lists.undo(); settle(hub); #expect(s.items[0].name == "A")
        hub.redo(with: other); #expect(s.items[0].name == "B"); hub.undo(with: other); #expect(s.items[0].name == "A"); #expect(!hub.undo(with: other))
    }

    // MARK: Names
    @Test func aTypedNameIsKept() {
        #expect(NamePrompt.kept(" Sunday ", instead: "") == "Sunday"); #expect(NamePrompt.kept("  ", instead: "Old") == nil, "a name cannot be emptied"); #expect(NamePrompt.kept("Old", instead: "Old") == nil)
    }

    // MARK: Order
    @Test func theHalfUnderThePointerDecides() {
        let size = CGSize(width: 100, height: 20), ids = ["a", "b", "c"]
        #expect(DropPlace(at: CGPoint(x: 90, y: 4), in: size) == .before && DropPlace(at: CGPoint(x: 9, y: 16), in: size) == .after)
        #expect(DropPlace(at: CGPoint(x: 90, y: 4), in: size, sideways: true) == .after)
        #expect(DropPlace.before.follower(of: "b", in: ids) == "b" && DropPlace.after.follower(of: "b", in: ids) == "c"); #expect(DropPlace.after.follower(of: "c", in: ids) == nil, "behind the last one is the end")
    }

    // MARK: Keys
    @MainActor final class Panel: ObservableObject { @Published var text = ""; @Published var left = false; let keys = ListKeys(); var pressed: [ListKeys.Key] = [] }
    struct Page: View {
        @ObservedObject var p: Panel
        var body: some View {
            VStack { SearchField("Search", text: $p.text) { p.left = true }; Color.clear.listKeys(p.keys) { k, _ in p.pressed.append(k) } }.frame(width: 200, height: 100)
        }
    }
    final class Show: NSView { override var acceptsFirstResponder: Bool { true } }
    private func window(_ p: Panel) -> (NSWindow, Show) {
        _ = NSApplication.shared
        let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 200, height: 100), styleMask: [.borderless], backing: .buffered, defer: false), show = Show(), host = NSHostingView(rootView: Page(p: p)); w.isReleasedWhenClosed = false
        w.contentView = host; host.addSubview(show); w.initialFirstResponder = show; host.layoutSubtreeIfNeeded(); for _ in 0..<5 { settle() }; return (w, show)
    }
    @Test func aListTakesItsKeysAndGivesThemBack() {
        let p = Panel(), (w, show) = window(p); w.makeFirstResponder(show); #expect(!p.keys.hasThem)
        p.keys.take(); #expect(p.keys.hasThem)
        for c in [125, 36, 51] as [UInt16] { w.firstResponder?.keyDown(with: key(c, in: w)) }; w.firstResponder?.tryToPerform(#selector(NSResponder.selectAll(_:)), with: nil)
        #expect(p.pressed == [.down, .open, .delete, .all])
        w.firstResponder?.keyDown(with: key(53, in: w)); #expect(p.pressed.last == .leave && w.firstResponder === show)
        #expect(ListKeys.key(key(49)) == nil && ListKeys.key(key(125, .command)) == nil, "Space and shortcuts go on driving the show"); #expect(ListKeys.key(key(124, .shift))?.extends == true)
    }
    @Test func escapeEmptiesTheSearch() throws {
        let p = Panel(), (w, _) = window(p)
        func all(_ v: NSView) -> [NSTextField] { (v as? NSTextField).map { [$0] } ?? v.subviews.flatMap(all) }
        let f = try #require(all(w.contentView!).first); w.makeFirstResponder(f); settle(); let e = try #require(w.firstResponder as? NSTextView); e.insertText("abc", replacementRange: NSRange(location: 0, length: 0)); settle(); #expect(p.text == "abc")
        e.doCommand(by: #selector(NSResponder.cancelOperation(_:))); for _ in 0..<5 { settle() }; #expect(p.text.isEmpty && p.left)
    }
    @Test func aShortcutIsHeardOnceOrNotAtAll() {
        let ear = ShortcutEar(); var got: [KeyShortcut] = []; func take(_ s: KeyShortcut) -> Bool { guard s.isAllowed else { return false }; got.append(s); return true }
        ear.start(take); #expect(ear.isListening && KeyShortcut.isRecording)
        #expect(ear.hear(key(0))); #expect(ear.isListening, "a letter alone drives the show, so it asks again")
        #expect(ear.hear(key(0, .command))); #expect(got.count == 1 && !ear.isListening && !KeyShortcut.isRecording); #expect(!ear.hear(key(1, .command)), "then the keys belong to the show")
        ear.start(take); #expect(ear.hear(key(53)) && !ear.isListening)
        let click = NSEvent.mouseEvent(with: .leftMouseDown, location: .zero, modifierFlags: [], timestamp: 0, windowNumber: 0, context: nil, eventNumber: 0, clickCount: 1, pressure: 1)!
        ear.start(take); #expect(!ear.hear(click), "the click does what it is meant to"); #expect(!ear.isListening && ear.wasJustEnded && got.count == 1)
    }

    // MARK: Words, menus, the tool that was open
    @Test func oneNameForOneThing() {
        var i = MediaItem(name: "a", path: "", kind: .video); i.playback = .loop; #expect(MediaEnd.now(i) == MediaEnd(i).title(i)); i.settings.loopCount = 3; #expect(MediaEnd.now(i) == "Loop 3 times")
        #expect(MediaPlace(isForeground: true).title == "Instead of the words"); #expect(!OutputLayer.clearable.contains(.mask) && OutputLayer.videoInput.title == "Video input")
    }
    @Test func theToolOpenLastComesBack() throws {
        let name = "amvon-tool-\(UUID().uuidString)", d = try #require(UserDefaults(suiteName: name)); defer { d.removePersistentDomain(forName: name) }
        let ui = UIRegistry(); ui.tool = "first"; ui.keepTool(in: d); ui.tool = "timers"
        let again = UIRegistry(); again.keepTool(in: d); #expect(again.tool == "timers"); let asked = UIRegistry(); asked.tool = "dj"; asked.keepTool(in: d); #expect(asked.tool == "dj", "what was asked for at the start comes first")
    }
    @Test func menusSayWhatTheyWouldDoNow() throws {
        let ui = UIRegistry(); var plays = false; ui.addMenu("Media", "Play", titleNow: { plays ? "Pause" : "Play" }, isEnabled: { plays }) {}
        ui.addMenu("Media", "Other") {}; let i = try #require(ui.menuItems.first)
        #expect(i.isEnabled?() == false && i.titleNow?() == "Play"); plays = true; #expect(i.isEnabled?() == true && i.titleNow?() == "Pause"); #expect(ui.menuItems[1].isEnabled == nil)
    }
}
