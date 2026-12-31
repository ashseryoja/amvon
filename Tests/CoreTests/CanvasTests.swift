import AppKit
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render

/// The canvas with boxes, in a window nobody sees: the mouse and the keys go the way they go in the app.
@Suite(.serialized) @MainActor struct CanvasTests {
    @MainActor final class Page: ObservableObject {
        @Published var frames: [String: ProRect] = ["a": ProRect(0, 0, 400, 200), "b": ProRect(100, 100, 400, 200), "out": ProRect(-400, 700, 500, 200)]
        @Published var selected: String?; @Published var turned = 0.0; var above = 0
    }
    struct Canvas: View {
        @ObservedObject var page: Page
        var body: some View {
            VStack(spacing: 0) {
                Color.clear.contentShape(.rect).onTapGesture { page.above += 1 }.frame(height: 60)
                BoxCanvas(size: ProSize(1920, 1080), items: page.frames.keys.sorted().map { .init(id: $0, name: $0, frame: page.frames[$0]!, turn: $0 == "a" ? page.turned : 0) }, selected: $page.selected, change: { page.frames[$0] = $1 }, remove: { page.frames[$0] = nil }) { Color.gray }.padding(.horizontal, 20)
                TextField("Name", text: .constant("")).frame(height: 20)
                Spacer(minLength: 0)
            }.frame(width: 520, height: 420)
        }
    }
    /// The canvas lies at 20, 60 and is 480 wide: a quarter of the slide.
    @MainActor final class Desk {
        let page = Page(), window: NSWindow, root: NSView
        init() {
            window = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: 520, height: 420), styleMask: [.titled], backing: .buffered, defer: false); window.isReleasedWhenClosed = false
            if #available(macOS 15, *) { root = NSHostingView(rootView: Canvas(page: page).allowsWindowActivationEvents(true)) } else { root = NSHostingView(rootView: Canvas(page: page)) }; window.contentView = root; window.orderBack(nil)
        }
        func settle(_ ms: Int = 40) async { try? await Task.sleep(for: .milliseconds(ms)); root.layoutSubtreeIfNeeded() }
        /// In points of the slide.
        func mouse(_ t: NSEvent.EventType, _ x: Double, _ y: Double) async { await mouse(t, at: CGPoint(x: 20 + x / 4, y: 60 + y / 4)) }
        func mouse(_ t: NSEvent.EventType, at p: CGPoint) async {
            window.sendEvent(NSEvent.mouseEvent(with: t, location: NSPoint(x: p.x, y: root.bounds.height - p.y), modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber, context: nil, eventNumber: 1, clickCount: 1, pressure: 1)!); await settle(25)
        }
        func click(_ x: Double, _ y: Double) async { await mouse(.leftMouseDown, x, y); await mouse(.leftMouseUp, x, y) }
        func drag(_ a: (Double, Double), _ b: (Double, Double)) async { await mouse(.leftMouseDown, a.0, a.1); await mouse(.leftMouseDragged, (a.0 + b.0) / 2, (a.1 + b.1) / 2); await mouse(.leftMouseDragged, b.0, b.1); await mouse(.leftMouseUp, b.0, b.1) }
        func key(_ code: UInt16, _ s: String, _ m: NSEvent.ModifierFlags = []) async {
            for t in [NSEvent.EventType.keyDown, .keyUp] { window.sendEvent(NSEvent.keyEvent(with: t, location: .zero, modifierFlags: m, timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber, context: nil, characters: s, charactersIgnoringModifiers: s, isARepeat: false, keyCode: code)!) }; await settle()
        }
        func tab(back: Bool = false) async { await key(48, back ? "\u{19}" : "\t", back ? .shift : []) }
    }

    @Test func handlesLieAboveOtherBoxesAndOutsideTheCanvas() async {
        let d = Desk(); await d.settle(120); defer { d.window.close() }
        await d.click(20, 20); #expect(d.page.selected == "a")
        await d.drag((400, 200), (500, 300)); #expect(d.page.frames["a"] == ProRect(0, 0, 500, 300), "the corner of a box under another one"); #expect(d.page.frames["b"] == ProRect(100, 100, 400, 200))
        // The corner of the picture itself: half of the handle lies beside it.
        await d.mouse(.leftMouseDown, at: CGPoint(x: 17, y: 57)); await d.mouse(.leftMouseDragged, at: CGPoint(x: 42, y: 57)); await d.mouse(.leftMouseUp, at: CGPoint(x: 42, y: 57)); #expect(d.page.frames["a"] == ProRect(100, 0, 400, 300))
        d.page.frames["a"] = ProRect(0, -300, 400, 500); await d.settle(); await d.mouse(.leftMouseDown, at: CGPoint(x: 60, y: 20)); await d.mouse(.leftMouseUp, at: CGPoint(x: 60, y: 20)); #expect(d.page.above == 1, "a box that sticks out does not cover what is around the canvas")
    }
    @Test func keysGoThroughTheBoxesAndOn() async {
        let d = Desk(); await d.settle(120); defer { d.window.close() }
        await d.click(1500, 900); #expect(d.page.selected == nil); await d.tab(); #expect(d.page.selected == "a"); await d.tab(); #expect(d.page.selected == "b"); await d.tab(back: true); #expect(d.page.selected == "a")
        await d.key(124, String(UnicodeScalar(NSRightArrowFunctionKey)!), [.shift, .numericPad, .function]); #expect(d.page.frames["a"]?.x == 10)
        await d.key(53, "\u{1b}"); #expect(d.page.selected == nil); await d.tab(back: true); #expect(d.page.selected == "out"); await d.key(51, "\u{7f}"); #expect(d.page.frames["out"] == nil && d.page.selected == nil)
    }
    @Test func afterTheLastBoxTabGoesOn() {
        let l = ["a", "b"]; #expect(BoxMath.next(nil, in: l, back: false) == "a" && BoxMath.next(nil, in: l, back: true) == "b"); #expect(BoxMath.next("a", in: l, back: false) == "b" && BoxMath.next("b", in: l, back: true) == "a")
        #expect(BoxMath.next("b", in: l, back: false) == nil && BoxMath.next("a", in: l, back: true) == nil); #expect(BoxMath.next(nil, in: [String](), back: false) == nil); #expect(BoxMath.next("gone", in: l, back: false) == "a")
    }
}
