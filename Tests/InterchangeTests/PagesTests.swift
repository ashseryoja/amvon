import AppKit
import Core
import DragRig
import ProFormat
import Render
import SwiftUI
import Testing
@testable import Interchange

/// The pages of the import window follow what changes while they are open.
@Suite(.serialized) @MainActor struct OpenPages {
    private func rig(_ m: InterchangeModel, _ p: InterchangeModel.Page) -> InputRig { m.page = p; return InputRig(InterchangeWindow(model: m).background(DS.bg).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark), CGSize(width: 1000, height: 640)) }
    private func until(_ r: InputRig, _ done: () -> Bool) async -> Bool { for _ in 0..<200 where !done() { await r.rest(20) }; return done() }

    /// After linking, the page says what is still missing instead of asking to look once more.
    @Test func missingMediaIsLookedForAgain() async throws {
        let s = try Scratch(), c = s.context(), m = InterchangeModel(c), media = m.media, job = m.job(.media)
        let gone = ["lake", "wood"].map { URL(fileURLWithPath: "/Volumes/Gone/\($0).png") }; for (n, u) in zip(["One", "Two"], gone) { try c.workspace.add(sample(n, media: u), to: "Songs") }
        let r = rig(m, .media); defer { r.close(); m.settings.save() }
        #expect(await until(r) { media.scan?.missing.count == 2 && !job.isRunning }); let id = try #require(media.scan?.missing.first { $0.name == "lake.png" }).id
        media.chosen[id] = try s.picture("found/lake.png"); media.relink(); #expect(await until(r) { job.report != nil }); #expect(job.report?.count(.failed) == 0)
        job.report = nil; #expect(await until(r) { !job.isRunning && media.scan?.missing.map(\.name) == ["wood.png"] })
        // Stopped on purpose: it does not begin by itself again.
        media.scanNow(); job.cancel(); #expect(await until(r) { !job.isRunning }); await r.rest(100); #expect(media.scan == nil && !job.isRunning)
    }
    @Test func newSongsComeIntoTheExport() async throws {
        let s = try Scratch(), c = s.context(), m = InterchangeModel(c), one = try c.workspace.add(sample("One"), to: "Songs"); m.exports.chosen = [one.standardizedFileURL, s("gone.pro").standardizedFileURL]
        let r = rig(m, .export); defer { r.close(); m.settings.save() }; await r.rest(150); #expect(m.exports.chosen == [one.standardizedFileURL], "what is gone is not counted")
        if let dir = ProcessInfo.processInfo.environment["AMVON_PICTURES"] { let v = r.view, b = try #require(v.bitmapImageRepForCachingDisplay(in: v.bounds)); v.cacheDisplay(in: v.bounds, to: b); try b.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: dir).appendingPathComponent("export.png")) }
        func press(_ y: Double) async -> Set<String> { await r.click(330, y); return Set(m.exports.chosen.map(\.lastPathComponent)) }
        #expect(await press(ExportPlace.row(0)) == []); let two = try c.workspace.add(sample("Two"), to: "Songs"); await r.rest(150); #expect(await press(ExportPlace.row(1)) == [two.lastPathComponent])
    }
    /// Where the rows of the list of songs are: under the header, the search and the name of the library.
    private enum ExportPlace { static func row(_ i: Int) -> Double { 138 + Double(i) * 34 } }
}
