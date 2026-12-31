import AppKit
import Core
import ProFormat
import SwiftUI
import Testing
@testable import Render

/// Numbers and times are typed in a window that is never shown.
@Suite(.serialized) @MainActor struct Controls {
    @MainActor final class Page: ObservableObject { @Published var number = 1.0; @Published var limit: Double? = 40; @Published var time = 60.0; @Published var sets = 0 }
    struct Form: View {
        @ObservedObject var page: Page
        var body: some View {
            VStack {
                NumberField("Length", $page.number, in: 0.1...60, step: 0.5, digits: 2, unit: "s", width: 80)
                NumberField(optional: "Limit", page.limit, in: 10...300) { page.limit = $0; page.sets += 1 }
                ValueField("Time", $page.time, text: { "\(Int($0)) min" }, parse: { Double($0.replacingOccurrences(of: " min", with: "")) })
                Color.clear.frame(height: 40)
            }.frame(width: 200, height: 200)
        }
    }
    @MainActor final class Desk {
        let page = Page(), window: NSWindow
        init() {
            _ = NSApplication.shared
            window = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 200, height: 200), styleMask: [.borderless], backing: .buffered, defer: false); window.isReleasedWhenClosed = false
            window.contentView = NSHostingView(rootView: Form(page: page)); settle(); #expect(!(window.firstResponder is NSText)); RunLoop.main.run(until: Date().addingTimeInterval(0.06))
        }
        func settle() { for _ in 0..<3 { window.contentView?.layoutSubtreeIfNeeded(); RunLoop.main.run(until: Date().addingTimeInterval(0.01)) } }
        var fields: [EntryField] { func all(_ v: NSView) -> [EntryField] { (v as? EntryField).map { [$0] } ?? v.subviews.flatMap(all) }; return all(window.contentView!).sorted { $0.convert($0.bounds, to: nil).minY > $1.convert($1.bounds, to: nil).minY } }
        func begin(_ n: Int) { fields[n].beginTyping() }
        func type(_ s: String) { (window.firstResponder as? NSTextView)?.insertText(s, replacementRange: NSRange(location: NSNotFound, length: 0)) }
        func press(_ s: Selector) { (window.firstResponder as? NSTextView)?.doCommand(by: s); settle() }
        func click(_ p: CGPoint) {
            // Nobody sends events to a window that is not shown, and following the mouse in one ends the whole run of tests:
            // the fields hear of the click by hand, those being typed in first, as a watcher of clicks does.
            let down = NSEvent.mouseEvent(with: .leftMouseDown, location: p, modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber, context: nil, eventNumber: 0, clickCount: 1, pressure: 1)!
            for f in fields where f.isEditing { f.clicked(down) }
            if let f = window.contentView?.hitTest(p) as? EntryField { window.makeFirstResponder(f); f.currentEditor()?.selectedRange = NSRange(location: 1, length: 0); f.clickEnded() }
            settle()
        }
    }

    @Test func typingReplacesTheNumberAndReturnGivesTheKeysBack() {
        let d = Desk(); #expect(d.fields.count == 3); #expect(d.fields[0].stringValue == "1")
        d.begin(0); d.type("5"); #expect(d.page.number == 1, "nothing changes while typing")
        d.press(#selector(NSResponder.insertNewline(_:))); #expect(d.page.number == 5); #expect(!(d.window.firstResponder is NSText)); #expect(d.fields[0].stringValue == "5")
        d.begin(0); d.type("7"); d.press(#selector(NSResponder.insertNewline(_:))); #expect(d.page.number == 7)
        // A comma, the unit, too much, and nothing at all.
        for (typed, result) in [("2,5", 2.5), ("3 s", 3), ("900", 60), ("", 60), ("abc", 60)] { d.begin(0); d.type(typed); if typed.isEmpty { d.press(#selector(NSResponder.deleteBackward(_:))) }; d.press(#selector(NSResponder.insertNewline(_:))); #expect(d.page.number == result) }
        #expect(d.fields[0].stringValue == "60")
    }
    @Test func arrowsStepAndEscapeTakesBack() {
        let d = Desk(); d.begin(0)
        d.press(#selector(NSResponder.moveUp(_:))); #expect(d.page.number == 1.5 && d.fields[0].stringValue == "1.5"); d.press(#selector(NSResponder.moveDownAndModifySelection(_:))); #expect(d.page.number == 0.1)
        d.type("9"); d.press(#selector(NSResponder.cancelOperation(_:))); #expect(d.page.number == 0.1 || d.page.number == 1); #expect(!(d.window.firstResponder is NSText))
    }
    @Test func aClickElsewhereFinishesTyping() {
        let d = Desk(), f = d.fields[0], middle = f.convert(CGPoint(x: f.bounds.midX, y: f.bounds.midY), to: nil)
        d.click(middle); #expect(d.fields[0].currentEditor()?.selectedRange == NSRange(location: 0, length: 1), "a click chooses the whole number")
        d.type("4"); d.click(CGPoint(x: 100, y: 5)); #expect(d.page.number == 4); #expect(!(d.window.firstResponder is NSText))
    }
    @Test func anOpenLimitAndOtherValues() {
        let d = Desk(); d.begin(1); d.press(#selector(NSResponder.deleteBackward(_:))); d.press(#selector(NSResponder.insertNewline(_:))); #expect(d.page.limit == nil && d.page.sets == 1)
        d.begin(1); d.type("5"); d.press(#selector(NSResponder.insertNewline(_:))); #expect(d.page.limit == 10)
        d.begin(2); d.type("90"); d.press(#selector(NSResponder.insertNewline(_:))); #expect(d.page.time == 90 && d.fields[2].stringValue == "90 min")
        d.begin(2); d.type("x"); d.press(#selector(NSResponder.insertNewline(_:))); #expect(d.page.time == 90 && d.fields[2].stringValue == "90 min")
    }
    @Test func aFieldThatGoesAwayKeepsWhatWasTyped() {
        let d = Desk(); d.begin(0); d.type("8"); d.window.contentView = NSView(); d.settle(); #expect(d.page.number == 8)
    }

    @Test func boxesHoldOnToLines() {
        let all = Snapping(size: ProSize(1920, 1080)), wide = BoxMath.moved(ProRect(0, 0, 1920, 200), by: CGSize(width: 4, height: 337), along: all, snap: 6)
        #expect(wide.frame == ProRect(0, 340, 1920, 200)); #expect(wide.lines == SnapLines(x: [0, 960, 1920], y: [540]))
        let r = BoxMath.moved(ProRect(0, 0, 400, 200), by: CGSize(width: 757, height: 300), along: all, snap: 10); #expect(r.frame == ProRect(760, 300, 400, 200) && r.lines == SnapLines(x: [960]))
        #expect(BoxMath.moved(ProRect(0, 0, 400, 200), by: CGSize(width: 757, height: 0), along: all, snap: 0).frame.x == 757)
        let beside = Snapping(size: ProSize(1920, 1080), others: [CGRect(x: 100, y: 700, width: 300, height: 100)]); #expect(BoxMath.moved(ProRect(0, 0, 50, 50), by: CGSize(width: 97, height: 300), along: beside, snap: 6).lines.x == [100])
        #expect(BoxMath.resized(ProRect(100, 100, 300, 200), handle: 4, by: CGSize(width: 563, height: 3), along: all, snap: 6).frame == ProRect(100, 100, 860, 203)); #expect(BoxMath.resized(ProRect(100, 100, 300, 200), handle: 3, by: CGSize(width: 563, height: 0), along: all, snap: 6).lines == SnapLines(x: [960]))
        #expect(BoxMath.resized(ProRect(100, 100, 300, 200), handle: 0, by: CGSize(width: 50, height: 20), along: all, snap: 0).frame == ProRect(150, 120, 250, 180))
        #expect(BoxMath.resized(ProRect(100, 100, 300, 200), handle: 0, by: CGSize(width: 5000, height: 0), along: all, snap: 0).frame.width == 10, "never turns inside out")
        #expect(BoxMath.resized(ProRect(0, 0, 400, 200), handle: 4, by: CGSize(width: 200, height: 0), along: all, snap: 0, keepShape: true).frame == ProRect(0, 0, 600, 300))
        // Turned by a quarter, the right handle points down and the far side stays.
        let t = BoxMath.resized(ProRect(100, 100, 200, 100), handle: 3, by: CGSize(width: 0, height: 100), along: all, snap: 6, turn: 90).frame; #expect(abs(t.width - 300) < 0.01 && abs(t.x - 50) < 0.01 && abs(t.y - 150) < 0.01)
    }
}
