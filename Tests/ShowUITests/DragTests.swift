import AppKit
import DragRig
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

/// Drags slides and rows from the click to where they land, in windows nobody sees.
@Suite(.serialized) @MainActor struct Drags {
    let c = temporaryContext(), model: ShowModel
    var lib: LibraryModel { model.library }
    init() { model = ShowModel(c); _ = model.library }

    /// The places of slides of equal size, in the order they are read.
    private func cells(_ rig: DragRig, _ n: Int) throws -> [CGRect] { let all = rig.areas.filter { $0.width < 500 && $0.height > 60 }; try #require(all.count == n, "\(rig.areas)"); return all }
    @Test func slidesLandBesideTheOneUnderThePointer() async throws {
        let d = try open(song("S", [("V", ["a", "b", "c"])]), in: c); model.options.style = .grid; model.options.size = 220
        let rig = DragRig(ShowView(model: model, advance: AutoAdvance(c)), CGSize(width: 1000, height: 600)); defer { rig.close() }; await rig.rest(300)
        let at = try cells(rig, 3), middle = { (i: Int) in CGPoint(x: at[i].midX - 20, y: at[i].midY - 10) }
        #expect(await rig.drag(middle(0), to: CGPoint(x: at[1].maxX - 20, y: at[1].midY))); await settle(); #expect(d.content.words() == ["b", "a", "c"])
        // From the Finder a picture goes onto the slide.
        let u = try Sample.gradient(c.workspace.mediaURL.appendingPathComponent("m.png"))
        #expect(await rig.drop([u as NSURL], at: middle(2))); #expect(await wait { d.content.cue(d.content.id("c"))?.actions.contains { $0.kind == .media } == true })
    }
    @Test func rowsOfTheSidebarLandWhereTheLineIs() async throws {
        let one = try open(song("One", [("V", ["a"])]), in: c), two = try open(song("Two", [("V", ["b"])]), in: c)
        let first = lib.addPlaylist("First").id, second = lib.addPlaylist("Second").id; lib.insert([one.url, two.url], in: first); lib.source = .playlist(first)
        func names(_ id: UUID) -> [String] { c.workspace.playlists.items.first { $0.id == id }!.items.map(\.name) }
        let rig = DragRig(Sidebar(library: lib, show: model), CGSize(width: 280, height: 700)); defer { rig.close() }; await rig.rest(300)
        // The library comes first, then two playlists and two entries.
        let all = rig.areas.filter { $0.height < 44 }.dropFirst().map { $0 }; try #require(all.count == 4, "\(rig.areas)")
        let left = { (i: Int) in CGPoint(x: all[i].minX + 60, y: all[i].midY) }, low = { (i: Int) in CGPoint(x: all[i].midX, y: all[i].maxY - 6) }
        #expect(await rig.drag(left(2), to: low(3))); await settle(); #expect(names(first) == ["Two", "One"])
        #expect(await rig.drag(left(2), to: CGPoint(x: all[1].midX, y: all[1].midY))); await settle(); #expect(names(first) == ["One"]); #expect(names(second) == ["Two"])
        #expect(await rig.drag(left(0), to: low(1))); await settle(); #expect(c.workspace.playlists.items.map(\.name) == ["Second", "First"])
    }
    /// Songs travel as files: out of the library into the Finder, and from the Finder into the library.
    @Test func songsGoOutAndComeInAsFiles() async throws {
        let one = try open(song("One", [("V", ["a"])]), in: c); lib.source = .library(c.workspace.libraries[0].url)
        let rig = DragRig(Sidebar(library: lib, show: model), CGSize(width: 280, height: 700)); defer { rig.close() }; await rig.rest(300)
        let list = try #require(rig.areas.last), items = try #require(await rig.pick(CGPoint(x: list.minX + 60, y: list.minY + 24)))
        let p = NSPasteboard(name: .init("amvon-out-\(UUID().uuidString)")); defer { p.releaseGlobally() }; p.clearContents(); p.writeObjects(items)
        #expect((p.readObjects(forClasses: [NSURL.self]) as? [URL])?.first?.lastPathComponent == one.url.lastPathComponent)
        let away = FileManager.default.temporaryDirectory.appendingPathComponent("Away \(UUID().uuidString.prefix(4)).pro"); try song("Away", [("V", ["z"])]).encoded().write(to: away); defer { try? FileManager.default.removeItem(at: away) }
        #expect(await rig.drop([away as NSURL], at: CGPoint(x: list.midX, y: list.maxY - 20))); #expect(await wait { lib.presentations.count == 2 })
    }
}
