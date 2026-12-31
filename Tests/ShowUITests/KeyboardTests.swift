import AppKit
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

@MainActor @Suite struct Keyboard {
    let c = temporaryContext(), module = ShowUIModule()
    init() { module.activate(c) }
    private final class Item: NSMenuItem {
        var run: () -> Void = {}
        @objc func fire() { run() }
    }
    private func press(_ key: String, _ m: NSEvent.ModifierFlags, code: UInt16) -> Bool {
        // The same menu the app shell builds from the registry.
        let menu = NSMenu(); menu.autoenablesItems = false
        for i in c.ui.menuItems { let n = Item(title: i.title, action: #selector(Item.fire), keyEquivalent: i.key); n.keyEquivalentModifierMask = i.modifiers; n.target = n; n.run = i.action; menu.addItem(n) }
        return menu.performKeyEquivalent(with: NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: m, timestamp: 0, windowNumber: 0, context: nil, characters: key, charactersIgnoringModifiers: key, isARepeat: false, keyCode: code)!)
    }
    private func f(_ n: Int) -> String { String(UnicodeScalar(UInt32(NSF1FunctionKey + n - 1))!) }

    @Test func functionKeysClearLayers() throws {
        let d = try open(song("S", [("V", ["a", "b"])]), in: c), codes: [UInt16] = [122, 120, 99, 118, 96, 97, 98]
        func fill() { c.commands.show(cue: d.content.cues[0].id, in: d); c.live.media = LiveMedia(MediaItem(name: "m", path: "/m.mov", kind: .video)); c.live.audio = LiveMedia(MediaItem(name: "a", path: "/a.mp3", kind: .audio)); c.live.props = [UUID()]; c.live.shownTimer = LiveTimer(id: UUID(), slide: ProSlide(size: ProSize(1920, 1080))); c.commands.show(cue: d.content.cues[1].id, in: d, asAnnouncement: true) }
        for t in ClearTarget.all { guard let k = t.key else { continue }; fill(); #expect(c.live.isActive(t.layer)); #expect(press(f(k), .function, code: codes[k - 1])); #expect(!c.live.isActive(t.layer), "\(t.title)"); #expect(ClearTarget.all.filter { c.live.isActive($0.layer) }.count == 5) }
        fill(); #expect(press(f(1), .function, code: codes[0])); #expect(OutputLayer.allCases.allSatisfy { !c.live.isActive($0) })
    }
    @Test func menuKeysAreUniqueAndStayOutOfTextFields() {
        let keys = c.ui.menuItems.filter { !$0.key.isEmpty }.map { "\($0.key.lowercased())|\($0.modifiers.union($0.key != $0.key.lowercased() ? .shift : []).rawValue)" }
        #expect(Set(keys).count == keys.count)
        // Command and an arrow move the caret in every text field.
        #expect(!c.ui.menuItems.contains { ["\u{F702}", "\u{F703}", "\u{F700}", "\u{F701}"].contains($0.key) && $0.modifiers == .command })
    }
    @Test func theSlidesHaveTheKeysAtStartAndAfterASearch() async throws {
        let model = try #require(module.model), d = try open(song("S", [("V", ["a", "b"])]), in: c)
        let view = HStack { Sidebar(library: model.library, show: model).frame(width: 280); ShowView(model: model, advance: AutoAdvance(c)) }.frame(width: 900, height: 500)
        let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 900, height: 500), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.contentView = NSHostingView(rootView: view)
        w.layoutIfNeeded(); #expect(await wait { w.firstResponder is SlideResponder }); #expect(w.initialFirstResponder is SlideResponder)
        func field(_ v: NSView) -> NSTextField? { (v as? NSTextField).flatMap { $0.isEditable ? $0 : nil } ?? v.subviews.lazy.compactMap(field).first }
        let search = try #require(field(w.contentView!)); w.makeFirstResponder(search); #expect(!model.hasFocus)
        model.library.open(d.url); #expect(w.firstResponder is SlideResponder); #expect(model.hasFocus)
    }
    /// ↑ and ↓ walk through what was found while the caret stays in the search, and Return opens that row.
    @Test func arrowsWalkThroughTheSearch() async throws {
        var cursor = ListCursor<Int>(); let rows = [4, 5, 6]; #expect(cursor.row(in: rows) == 4); cursor.move(1, in: rows); cursor.move(1, in: rows); cursor.move(1, in: rows); #expect(cursor.row(in: rows) == 6)
        #expect(cursor.row(in: [6, 7]) == 6); #expect(cursor.row(in: [7, 8]) == 7); cursor.move(-1, in: rows); #expect(cursor.row(in: rows) == 5); #expect(cursor.row(in: []) == nil)
        let model = try #require(module.model); for n in ["River A", "River B"] { _ = try open(song(n, [("V", ["x"])]), in: c) }; model.library.refresh()
        let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 900, height: 500), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false
        w.contentView = NSHostingView(rootView: HStack { Sidebar(library: model.library, show: model).frame(width: 280); ShowView(model: model, advance: AutoAdvance(c)) }.frame(width: 900, height: 500))
        w.layoutIfNeeded(); #expect(await wait { w.firstResponder is SlideResponder })
        func field(_ v: NSView) -> NSTextField? { (v as? NSTextField).flatMap { $0.isEditable ? $0 : nil } ?? v.subviews.lazy.compactMap(field).first }
        #expect(await wait { !model.library.isIndexing }); model.library.query = "river"; #expect(await wait { model.library.hits.count == 2 }); await settle(0.1)
        w.makeFirstResponder(try #require(field(w.contentView!)))
        func key(_ code: UInt16, _ s: String) { for t in [NSEvent.EventType.keyDown, .keyUp] { w.sendEvent(NSEvent.keyEvent(with: t, location: .zero, modifierFlags: [], timestamp: 0, windowNumber: w.windowNumber, context: nil, characters: s, charactersIgnoringModifiers: s, isARepeat: false, keyCode: code)!) } }
        key(125, "\u{F701}"); await settle(0.05); key(36, "\r"); #expect(await wait(1) { model.library.query.isEmpty }, "\(model.library.query)"); #expect(model.document?.content.name == "River B")
    }
}
