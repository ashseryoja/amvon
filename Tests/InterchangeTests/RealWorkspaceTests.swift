import Foundation
import Testing
import Core
import ProFormat
@testable import Interchange

/// Runs only when AMVON_PP_SOURCE names a copy of a ProPresenter workspace. Prints counts, never names or text of songs.
@MainActor @Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_PP_SOURCE"] != nil)) struct RealWorkspace {
    @Test func importsEverything() async throws {
        let source = ProPresenterSource(root: URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_PP_SOURCE"]!))
        let before = try Tree.fingerprint(source.root)
        let kept = ProcessInfo.processInfo.environment["AMVON_PP_TARGET"] // a folder to keep the result in, for looking at the app with it
        let c = AppContext(workspace: Workspace(root: kept.map { URL(fileURLWithPath: $0) } ?? FileManager.default.temporaryDirectory.appendingPathComponent("amvon-real-\(UUID())")))
        defer { if kept == nil { try? FileManager.default.removeItem(at: c.workspace.root) } }
        let t = Date(), inv = await Task.detached { source.inventory() }.value
        print("REAL inventory \(String(format: "%.1f", Date().timeIntervalSince(t))) s:", inv.libraries.map { "\($0.presentations.count)+\($0.others.count)" }, "themes", inv.themes.count, inv.counts.map { "\($0.key.rawValue)=\($0.value)" }.sorted(), "missing macros", inv.missingMacros.map { "\($0.id.prefix(8)) \($0.uses)" }, "media", inv.mediaFiles.count, "MB", inv.mediaBytes >> 20, "missing", inv.missingMedia, "damaged", inv.damaged.count, inv.problems)
        let t2 = Date(), importer = ProPresenterImporter(source, options: ProPresenterOptions(), workspace: c.workspace, documents: c.documents)
        let r = await importer.run(inv)
        print("REAL import \(String(format: "%.1f", Date().timeIntervalSince(t2))) s")
        for l in r.lines { print("REAL  \(l.level)", l.level == .skipped || l.text.contains("Playlist") ? String(l.text.prefix(70)) : l.text, l.detail.count > 200 ? "(\(l.detail.count) characters)" : l.level == .skipped ? "…" : l.detail) }
        #expect(r.count(.failed) == 0)
        // Every presentation has the same bytes as its source.
        var n = 0
        for l in inv.libraries { for u in l.presentations { #expect(try Data(contentsOf: u) == Data(contentsOf: c.workspace.librariesURL.appendingPathComponent(l.name).appendingPathComponent(u.lastPathComponent))); n += 1 } }
        #expect(n == inv.presentationCount)
        let look = try #require(c.workspace.looks.items.first)
        print("REAL look", look.name, look.screens.values.map { "\($0.theme?.theme ?? "-") \($0.layers.map(\.rawValue).sorted())" }, "live", importer.liveLook == look.id)
        for s in look.screens { #expect(c.workspace.screens.items.contains { $0.id == s.key }); #expect(c.workspace.themeSlide(s.value.theme) != nil) }
        for m in inv.missingMacros { #expect(c.workspace.macros.items.contains { $0.id == m.id && $0.name == m.name }) }
        print("REAL playlists", c.workspace.playlists.items.map { "\($0.items.count) items, folder \($0.folder == nil ? "none" : "yes")" }, "missing", c.workspace.playlists.items.flatMap(\.items).filter { if case .presentation(let p, _) = $0.content { !FileManager.default.fileExists(atPath: p) } else { false } }.count)
        print("REAL media lists", c.workspace.media.items.map { "\($0.isAudio ? "audio" : "media") \($0.items.count)" }, "screens", c.workspace.screens.items.map { "\($0.name) stage \($0.isStage) \($0.size) \($0.outputs.map(\.kind))" })
        print("REAL stage", c.workspace.stageLayouts.items.map { "\($0.name): \($0.boxes.map { "\($0.content)" })" }, "timers", c.workspace.timers.items.map(\.kind))
        // A second run adds nothing.
        let again = await ProPresenterImporter(source, options: ProPresenterOptions(), workspace: c.workspace, documents: c.documents).run(inv)
        #expect(!again.text.contains(" copied")); #expect(!again.text.contains(" added")); #expect(again.count(.failed) == 0)
        for l in again.lines where l.level != .note { print("AGAIN \(l.level)", String(l.text.prefix(80))) }
        #expect(try Tree.fingerprint(source.root) == before)
    }
}

/// Runs only when AMVON_BIBLE names a copy of a Bible file. Prints counts and book names, never text.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_BIBLE"] != nil)) struct RealBible {
    @Test func reads() throws {
        let t = Date(), b = try BibleFile.read(URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_BIBLE"]!))
        print("BIBLE \(String(format: "%.1f", Date().timeIntervalSince(t))) s", b.language, b.books.count, "books", b.verseCount, "verses; Greek psalms", b.usesGreekPsalms, "codes", b.books.map(\.code).joined(separator: " "))
        let d = try JSONEncoder().encode(b), t2 = Date(), again = try JSONDecoder().decode(Bible.self, from: d); print("BIBLE load \(String(format: "%.2f", Date().timeIntervalSince(t2))) s, \(d.count >> 20) MB")
        let t3 = Date(), s = BibleSearch(again); print("BIBLE index \(String(format: "%.2f", Date().timeIntervalSince(t3))) s")
        let t4 = Date(), r = s.search("Աստված"); print("BIBLE search \(String(format: "%.3f", Date().timeIntervalSince(t4))) s, \(r.total) found"); #expect(r.total > 0)
        for x in b.books { #expect(ReferenceParser.parse("\(x.name) 1:1", names: b.books.map { ($0.name, $0.code) }).passages.first?.book == x.code) }
        #expect(b.books.allSatisfy { !$0.chapters.contains(where: \.isEmpty) })
    }
}
