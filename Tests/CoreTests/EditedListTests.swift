import AppKit
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render

/// The actions every list in a window has, and the names in it.
@Suite(.serialized) @MainActor struct EditedLists {
    private func settle(_ hub: UndoHub) { for _ in 0..<100 { Timer.scheduledTimer(withTimeInterval: 0.001, repeats: false) { _ in }; RunLoop.main.run(until: Date().addingTimeInterval(0.01)); if hub.lists.groupingLevel == 0 { return } } }
    private func list() -> EditedList<MaskSpec> {
        let s = Store<MaskSpec>(FileManager.default.temporaryDirectory.appendingPathComponent("amvon-edited-\(UUID().uuidString).json")); s.items = ["A", "B", "C"].map { MaskSpec(name: $0, slide: Data()) }
        return EditedList(s, "mask", UndoHub())
    }
    private func names(_ l: EditedList<MaskSpec>) -> [String] { l.items.map(\.name) }

    @Test func everyActionIsTakenBack() throws {
        let l = list(), id = l.items.map(\.id); var seen = [names(l)]
        func did(_ f: () -> Void) { f(); settle(l.undo); seen.append(names(l)) }
        did { l.add(MaskSpec(name: "B", slide: Data()), after: id[0]) }; #expect(seen.last == ["A", "B 2", "B", "C"])
        did { l.duplicate(id[2]) { $0.slide = Data([1]) } }; #expect(seen.last == ["A", "B 2", "B", "C", "C copy"] && l.items.last?.slide == Data([1]))
        did { l.move(id[2], before: id[0]) }; #expect(seen.last == ["C", "A", "B 2", "B", "C copy"]); did { l.move(id[2], by: 1) }; did { l.move(id[0], before: nil) }
        did { l.rename(id[1], "  Frame ") }; #expect(seen.last?.contains("Frame") == true); did { l.delete(id[2]) }; #expect(l[id[2]] == nil); #expect(l.undo.lists.undoActionName == "Delete mask")
        l.rename(id[1], "  "); l.move(id[1], by: 9); settle(l.undo); #expect(names(l) == seen.last, "nothing to do is nothing to take back")
        for want in seen.dropLast().reversed() { l.undo.undoLists(); settle(l.undo); #expect(names(l) == want) }; #expect(!l.undo.lists.canUndo)
    }
    @Test func movesStayAmongThoseShownTogether() {
        var a = ["1", "x", "2", "3"].map { MaskSpec(name: $0, slide: Data()) }; let two = a[2].id
        a.move(two, by: -1) { $0.name != "x" }; #expect(a.map(\.name) == ["2", "x", "1", "3"]); a.move(two, by: -1) { $0.name != "x" }; #expect(a.map(\.name) == ["2", "x", "1", "3"])
    }
    @Test func arrowsAndDeletionsKnowTheNeighbour() {
        let l = ["a", "b", "c"]; #expect(l.step(from: nil, by: 1) == "a" && l.step(from: nil, by: -1) == "c" && l.step(from: "b", by: 1) == "c" && l.step(from: "c", by: 1) == "c"); #expect([String]().step(from: nil, by: 1) == nil)
        #expect(l.neighbour(of: "a") == "b" && l.neighbour(of: "c") == "b" && ["a"].neighbour(of: "a") == nil)
    }
    /// The message in a window takes back what was done there, not what was done in the main window.
    @Test func aWindowSaysWhatItTookOut() {
        let c = AppContext(workspace: Workspace(root: FileManager.default.temporaryDirectory.appendingPathComponent("amvon-notice-\(UUID())"))), l = list(), other = list()
        let main = EditedList(other.store, "mask", c.undo); main.delete(main.items[0].id); settle(c.undo)
        l.delete(l.items[0].id); c.postUndoable("Deleted “A”.", by: l.undo); settle(l.undo); #expect(c.ui.notices.current?.button == "Undo"); c.ui.notices.current?.action?(); #expect(names(l) == ["A", "B", "C"] && names(main) == ["B", "C"])
    }

    // MARK: Names
    @MainActor final class Page: ObservableObject { @Published var shown = 0; @Published var names = ["First", "Second"] }
    struct Editor: View {
        @ObservedObject var page: Page
        var body: some View { let n = page.shown; NameField("Name", page.names[n]) { page.names[n] = $0 }.id(n).frame(width: 200, height: 60) }
    }
    @Test func aNameCountsWhenSomethingElseIsShown() async throws {
        let page = Page(), w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 200, height: 60), styleMask: [.borderless], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.contentView = NSHostingView(rootView: Editor(page: page))
        func settle() async { try? await Task.sleep(for: .milliseconds(70)); w.contentView?.layoutSubtreeIfNeeded() }
        func field() -> EntryField? { func all(_ v: NSView) -> [EntryField] { (v as? EntryField).map { [$0] } ?? v.subviews.flatMap(all) }; return all(w.contentView!).first }
        func type(_ s: String) throws { let f = try #require(field()); f.beginTyping(); (w.firstResponder as? NSTextView)?.insertText(s, replacementRange: NSRange(location: NSNotFound, length: 0)) }
        await settle(); try type(" Third "); page.shown = 1; await settle(); #expect(page.names == ["Third", "Second"]); #expect(field()?.stringValue == "Second")
        try type("  "); (w.firstResponder as? NSTextView)?.doCommand(by: #selector(NSResponder.insertNewline(_:))); await settle(); #expect(page.names[1] == "Second" && field()?.stringValue == "Second", "an empty name is refused")
    }
}
