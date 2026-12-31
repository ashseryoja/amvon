import AppKit
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

/// Draws every view with neutral content for looking at it. Runs only when AMVON_SHOTS names a folder outside the repo.
@MainActor @Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_SHOTS"] != nil)) struct Snapshots {
    let out = URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_SHOTS"] ?? "/tmp")
    let c: AppContext, model: ShowModel, advance: AutoAdvance
    init() throws {
        c = temporaryContext(); try Sample.fill(c.workspace); model = ShowModel(c); advance = AutoAdvance(c)
        #expect(model.library.open(c.workspace.libraries.first { $0.name != "Evening" }!.url.appendingPathComponent("Morning river.pro")))
        model.library.source = .playlist(c.workspace.playlists.items[0].id)
    }
    func shot(_ name: String, _ size: CGSize, _ view: some View) async {
        let host = NSHostingView(rootView: ZStack { Color.black; view }.frame(width: size.width, height: size.height).tint(.white).foregroundStyle(DS.ink).font(DS.body).toggleStyle(.ds).environment(\.colorScheme, .dark))
        let w = NSWindow(contentRect: CGRect(origin: .zero, size: size), styleMask: [.borderless], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.appearance = NSAppearance(named: .darkAqua); w.contentView = host
        await settle(0.7); host.layoutSubtreeIfNeeded(); w.displayIfNeeded()
        let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds)!; host.cacheDisplay(in: host.bounds, to: rep)
        try? rep.representation(using: .png, properties: [:])!.write(to: out.appendingPathComponent(name + ".png")); w.close()
    }
    func panel(_ v: some View) -> some View { v.frame(maxWidth: .infinity, maxHeight: .infinity).dsPanel().padding(10) }
    func whole(_ name: String, _ size: CGSize = CGSize(width: 1440, height: 860)) async {
        await shot(name, size, HStack(spacing: 10) {
            Sidebar(library: model.library, show: model).frame(width: 280).frame(maxHeight: .infinity).dsPanel()
            ShowView(model: model, advance: advance).frame(maxWidth: .infinity, maxHeight: .infinity).dsPanel()
            VStack(spacing: 10) { PreviewPanel(model: model).dsPanel(); Spacer() }.frame(width: 320)
        }.padding(10))
    }
    @Test func grid() async throws {
        _ = await wait { model.facts.count > 7 }
        await whole("grid")
        model.show(model.entries[2]); model.selection = [model.entries[4].id, model.entries[5].id]; c.live.audienceEnabled = true; model.typed = "7"
        await whole("grid-live")
        model.mark = .after(model.entries[1].id); model.typed = ""; await whole("grid-drop"); model.mark = nil
        model.options.size = 150; await whole("grid-small"); model.options.size = 340; await whole("grid-large", CGSize(width: 1100, height: 700))
    }
    @Test func otherStyles() async throws {
        _ = await wait { model.facts.count > 7 }
        model.options.style = .list; model.show(model.entries[1]); await whole("list")
        model.options.style = .text; await whole("text")
        model.library.open(c.workspace.playlists.items[0].items[1], in: c.workspace.playlists.items[0].id); await settle(); await whole("elsewhere", CGSize(width: 1240, height: 700))
    }
    @Test func arrangements() async throws {
        model.useArrangement(model.document!.content.arrangements[1].id); model.showsArrangements = true; await settle(); await whole("arrangements")
        model.useArrangement(nil); await settle(); await whole("arrangements-none")
    }
    @Test func sides() async throws {
        let lib = model.library; lib.source = .library(c.workspace.libraries.first { $0.name != "Evening" }!.url)
        await settle(); await shot("side-library", CGSize(width: 300, height: 860), panel(Sidebar(library: lib, show: model)))
        lib.filter = "ri"; await settle(); await shot("side-filter", CGSize(width: 300, height: 860), panel(Sidebar(library: lib, show: model)))
        lib.filter = "zzz"; await settle(); await shot("side-filter-none", CGSize(width: 300, height: 860), panel(Sidebar(library: lib, show: model))); lib.filter = ""
        lib.query = "the"; _ = await wait { !lib.hits.isEmpty }; await shot("side-search", CGSize(width: 300, height: 860), panel(Sidebar(library: lib, show: model)))
        lib.query = "zzz"; await settle(0.3); await shot("side-search-none", CGSize(width: 300, height: 500), panel(Sidebar(library: lib, show: model)))
        lib.query = ""; let e = lib.addPlaylist("Empty plan"); lib.source = .playlist(e.id); await settle(); await shot("side-empty", CGSize(width: 300, height: 860), panel(Sidebar(library: lib, show: model)))
    }
    @Test func troubleAndNothing() async throws {
        let d = model.document!; model.setEnabled(false, [d.content.cues[1].id]);
        var o = d.content; o.name = "x"; try o.encoded().write(to: d.url); try FileManager.default.setAttributes([.modificationDate: Date().addingTimeInterval(9)], ofItemAtPath: d.url.path); d.saveNow(); await settle()
        await shot("problem", CGSize(width: 900, height: 420), panel(ShowView(model: model, advance: advance)))
        c.documents.current = nil; await settle(); await shot("nothing", CGSize(width: 900, height: 420), panel(ShowView(model: model, advance: advance)))
    }
    @Test func advancing() async throws {
        model.setAdvance(8, nil, loop: true); model.rebuild(); model.show(model.entries[0]); await settle(0.1); await shot("advance", CGSize(width: 900, height: 520), panel(ShowView(model: model, advance: advance)))
    }
    @Test func sheets() async throws {
        let all: [(String, Sheet)] = [("name", .name(NameRequest(title: "Rename presentation", text: "Morning river", button: "Rename") { _ in })), ("confirm", .confirm(Confirm(title: "Move “Morning river” to the Trash?", text: "It is on air now. You can put it back from the Trash in Finder. Playlists that use it will show a missing file.", button: "Move to Trash") {})),
            ("advance", .advance(model.targets())), ("new", .newPresentation), ("key", .hotKey(HotKeyRequest(title: "Hot key", current: 17) { _ in })), ("pick", .pick(playlist: c.workspace.playlists.items[0].id, before: nil))]
        for (n, s) in all { await shot("sheet-\(n)", CGSize(width: 520, height: n == "pick" ? 560 : 360), SheetView(sheet: s, model: model)) }
    }
    @Test func settingsPages() async throws {
        await shot("settings-general", CGSize(width: 640, height: 640), panel(GeneralSettings(model: model).padding(24)))
        await shot("settings-groups", CGSize(width: 640, height: 640), panel(NamedColorSettings(store: c.workspace.groupColors, hint: "Offered when you group slides. A key shows the first slide of its group.", hasKeys: true, noun: "group")))
        await shot("settings-labels", CGSize(width: 640, height: 400), panel(NamedColorSettings(store: c.workspace.slideLabels, hint: "Offered in the label menu of a slide.", hasKeys: false, noun: "label")))
    }
}
