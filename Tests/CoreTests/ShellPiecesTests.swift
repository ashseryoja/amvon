import AppKit
import SwiftUI
import Testing
@testable import Core
@testable import Render

/// Pieces of the menus and windows.
@Suite(.serialized) @MainActor struct ShellPieces {
    @Test func menusSayWhatTheyWouldDoAndAreGreyOtherwise() throws {
        _ = NSApplication.shared
        let ui = UIRegistry(); var plays = false, has = false, runs = 0
        ui.addMenu("Media", "Play or pause", key: "p", titleNow: { plays ? "Pause" : "Play" }, isEnabled: { has }) { runs += 1 }; ui.addMenu("Media", "Import…") { runs += 10 }
        let m = NSMenu(); ui.menuItems.forEach { m.addItem(ActionItem($0)) }
        m.update(); #expect(m.items.map(\.title) == ["Play", "Import…"]); #expect(m.items.map(\.isEnabled) == [false, true])
        has = true; plays = true; m.update(); #expect(m.items[0].title == "Pause" && m.items[0].isEnabled); m.performActionForItem(at: 0); m.performActionForItem(at: 1); #expect(runs == 11)
    }
    @Test func menusOfOneModuleCanBeGreyToo() {
        _ = NSApplication.shared
        let ui = UIRegistry(); var has = false; ui.addMenu("Object", "Stays") {}
        for _ in 0..<2 { ui.setMenu("Object", owner: "editor", items: [("Copy", "c", .command, { has }, {}), ("Zoom in", "=", .command, { true }, {})]) }
        let m = NSMenu(); ui.menuItems.forEach { m.addItem(ActionItem($0)) }
        m.update(); #expect(m.items.map(\.title) == ["Stays", "Copy", "Zoom in"]); #expect(m.items.map(\.isEnabled) == [true, false, true]); has = true; m.update(); #expect(m.items[1].isEnabled)
    }
    @Test func windowsOpenWhereTheyCanBeSeen() {
        let screen = CGRect(x: 0, y: 0, width: 1440, height: 860), second = CGRect(x: 1440, y: 200, width: 1920, height: 1055), least = CGSize(width: 700, height: 420)
        func fit(_ f: CGRect, _ s: [CGRect]) -> CGRect { WindowPlace.fitting(f, smallest: least, on: s) }
        let there = CGRect(x: 1600, y: 300, width: 900, height: 600); #expect(fit(there, [screen, second]) == there)
        // The second screen is gone: into the middle of the first one, no larger than it.
        #expect(fit(there, [screen]) == CGRect(x: 270, y: 130, width: 900, height: 600)); #expect(fit(CGRect(x: 3000, y: 0, width: 1800, height: 1000), [screen]) == screen)
        // Half over the edge is fine as long as its upper edge can be taken; above the screen it cannot.
        let half = CGRect(x: -500, y: 100, width: 900, height: 600); #expect(fit(half, [screen]) == half); #expect(fit(CGRect(x: 100, y: 500, width: 900, height: 600), [screen]).maxY <= 860)
        // Too small grows downwards.
        #expect(fit(CGRect(x: 100, y: 500, width: 300, height: 200), [screen]) == CGRect(x: 100, y: 280, width: 700, height: 420)); #expect(fit(there, []) == there)
    }
    /// Without the switch of the app nothing is remembered, and a window is never smaller than it may be.
    @Test func windowsKeepTheirSmallestSize() {
        _ = NSApplication.shared
        let w = NSWindow(contentRect: CGRect(x: 100, y: 100, width: 300, height: 200), styleMask: [.titled, .resizable], backing: .buffered, defer: true); w.isReleasedWhenClosed = false
        w.keepPlace("Test", smallest: CGSize(width: 500, height: 400)); #expect(w.contentMinSize == CGSize(width: 500, height: 400)); #expect(w.contentLayoutRect.size == CGSize(width: 500, height: 400)); #expect(w.frameAutosaveName.isEmpty)
    }
    /// Closed and opened again it is where it was left; a second one of its kind opens beside it.
    @Test func windowsComeBackWhereTheyWere() throws {
        _ = NSApplication.shared; let name = "Test " + UUID().uuidString, screen = try #require(NSScreen.screens.first).visibleFrame
        WindowPlace.isRemembered = true; defer { WindowPlace.isRemembered = false; NSWindow.removeFrame(usingName: name) }
        func open() -> NSWindow { let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 600, height: 400), styleMask: [.titled, .resizable], backing: .buffered, defer: true); w.isReleasedWhenClosed = false; w.center(); w.keepPlace(name, smallest: CGSize(width: 300, height: 200)); return w }
        let left = CGRect(x: screen.minX + 60, y: screen.minY + 70, width: 520, height: 340)
        let first = open(); first.setFrame(left, display: false); first.saveFrame(usingName: name)
        let second = open(); #expect(second.frame == left.offsetBy(dx: 24, dy: -24))
        first.setFrameAutosaveName(""); #expect(open().frame == left)
    }
    /// Names look like the words around them, numbers keep the width of their digits.
    @Test func namesAreWrittenLikeWords() async {
        func font(_ v: some View) async -> NSFont? {
            let h = NSHostingView(rootView: v.frame(width: 200)); h.frame = CGRect(x: 0, y: 0, width: 200, height: 40); h.layoutSubtreeIfNeeded(); try? await Task.sleep(for: .milliseconds(30))
            func field(_ v: NSView) -> NSTextField? { (v as? NSTextField) ?? v.subviews.lazy.compactMap(field).first }; return field(h)?.font
        }
        #expect(await font(NameField("Name", "Song 11") { _ in }) == DSFonts.words(13)); #expect(await font(NumberField("Size", 11) { (_: Double) in }) == DSFonts.digits(13))
    }
}
