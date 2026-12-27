import Core
import Foundation
import ProFormat
import Testing
@testable import Interchange

@Suite @MainActor struct BackupTests {
    private func setUp(_ s: Scratch, _ name: String = "Workspace") throws -> (AppContext, BackupKeeper, Store<InterchangeSettings>, BibleShelf) {
        let c = s.context(name), st = Store<InterchangeSettings>(c.workspace.root.appendingPathComponent("Settings/interchange.json"), defaults: [InterchangeSettings()]), b = BibleShelf(c.workspace)
        return (c, BackupKeeper(c, settings: st, shelf: b), st, b)
    }
    @Test func aBackupHoldsTheWorkspace() async throws {
        let s = try Scratch(), (c, k, _, _) = try setUp(s), u = try c.workspace.add(sample("One"), to: "Songs"); try s.picture("Workspace/Media/big.png")
        c.workspace.timers.items = [TimerSpec(name: "Break", kind: .countdown(seconds: 60))]
        let b = try await k.make(.manual), z = try ZipReader(url: b.url)
        #expect(try z.data("Libraries/Songs/One.pro") == Data(contentsOf: u)); #expect(z.entry("Settings/timers.json") != nil); #expect(z.entry("Media/big.png") == nil); #expect(!z.entries.contains { $0.name.hasPrefix("Backups") })
        #expect(b.manifest.presentations == 1); #expect(k.files == [b]); #expect(b.url.deletingLastPathComponent().path == c.workspace.backupsURL.appendingPathComponent("Workspace").path)
        #expect(try Backups.compare(b, with: c.workspace.root).allSatisfy { !$0.differs })
    }
    @Test func scheduleAndLimit() async throws {
        let s = try Scratch(), (c, k, st, _) = try setUp(s); try c.workspace.add(sample("One"), to: "Songs"); st.items[0].backupLimit = 3
        #expect(await k.runIfDue() != nil); #expect(await k.runIfDue() == nil) // not yet
        let tomorrow = Date().addingTimeInterval(90_000); #expect(await k.runIfDue(now: tomorrow) == nil) // time, but nothing changed
        try c.workspace.add(sample("Two"), to: "Songs"); #expect(await k.runIfDue(now: tomorrow) != nil)
        st.items[0].backupSchedule = .off; try c.workspace.add(sample("Three"), to: "Songs"); #expect(await k.runIfDue(now: tomorrow) == nil)
        let mine = try await k.make(.manual)
        for _ in 0..<4 { try await k.make(.automatic) }
        #expect(k.files.filter { $0.manifest.kind == .automatic }.count == 3); #expect(k.files.contains(mine)) // made by hand stays
    }
    @Test func restoringShowsAndPutsBack() async throws {
        let s = try Scratch(), (c, k, _, _) = try setUp(s), ws = c.workspace, one = try ws.add(sample("One"), to: "Songs"), two = try ws.add(sample("Two"), to: "Songs"), first = try Data(contentsOf: one)
        ws.timers.items = [TimerSpec(name: "Break", kind: .countdown(seconds: 60))]; var p = Playlist(name: "Sunday"); p.items = [PlaylistItem(name: "One", content: .presentation(path: one.path, arrangement: nil))]; ws.playlists.items = [p]
        try s.write("Workspace/Settings/other-module.json", "[1]")
        let b = try await k.make(.manual)
        // Life goes on: one song is edited in an open document, one deleted, one added, a list and somebody's settings change.
        let d = try c.documents.document(one); d.edit("x") { $0.name = "Changed" }; try d.save(); try FileManager.default.removeItem(at: two); let three = try ws.add(sample("Three"), to: "Songs"), changed = try Data(contentsOf: one)
        ws.timers.items = []; ws.timers.save(); try s.write("Workspace/Settings/other-module.json", "[2]")
        let parts = try Backups.compare(b, with: ws.root), songs = try #require(parts.first { $0.id == "Libraries" })
        #expect(songs.missing == ["Songs/Two"] && songs.changed == ["Songs/One"] && songs.onlyHere == 1); #expect(parts.first { $0.title == "Timers" }?.differs == true); #expect(parts.first { $0.title == "Playlists" }?.differs == false); #expect(parts.first { $0.title == "Other Module" }?.differs == true)

        let r = await k.restore(b, parts: ["Libraries", "Settings/timers.json", "Settings/other-module.json"])
        #expect(r.count(.failed) == 0, "\(r.text)"); #expect(try Data(contentsOf: one) == first); #expect(FileManager.default.fileExists(atPath: two.path)); #expect(FileManager.default.fileExists(atPath: three.path)) // newer things stay
        #expect(d.content.name == "One"); #expect(ws.timers.items.map(\.name) == ["Break"]); #expect(try String(contentsOf: s("Workspace/Settings/other-module.json"), encoding: .utf8) == "[1]"); #expect(r.text.contains("Quit and open Amvon again"))
        // The state before the restore can be brought back as well.
        let safety = try #require(k.files.first { $0.manifest.kind == .beforeRestore }); #expect(try ZipReader(url: safety.url).data("Libraries/Songs/One.pro") == changed)
        #expect(await k.restore(b, parts: ["Libraries"]).text.contains("already the same"))
    }
    @Test func aBackupMovesToAnotherPlace() async throws {
        let s = try Scratch(), (a, k, _, _) = try setUp(s, "A"), one = try a.workspace.add(sample("One"), to: "Songs"); var p = Playlist(name: "Sunday"); p.items = [PlaylistItem(name: "One", content: .presentation(path: one.path, arrangement: nil))]; a.workspace.playlists.items = [p]
        let b = try await k.make(.manual), (other, k2, _, _) = try setUp(s, "B")
        let r = await k2.restore(b, parts: Set(try Backups.compare(b, with: other.workspace.root).map(\.id))); #expect(r.count(.failed) == 0, "\(r.text)")
        guard case .presentation(let path, _)? = other.workspace.playlists.items.first?.items.first?.content else { Issue.record("no playlist"); return }
        #expect(path == other.workspace.librariesURL.appendingPathComponent("Songs/One.pro").path); #expect(FileManager.default.fileExists(atPath: path)); #expect(other.workspace.looks.items.contains { $0.id == other.live.lookID })
    }
    @Test func orderOfSetsDoesNotCount() {
        func same(_ a: String, _ b: String) -> Bool { Backups.canonical(Data(a.utf8)) == Backups.canonical(Data(b.utf8)) }
        #expect(same(#"[{"id":"A","layers":["x","y"]}]"#, #"[{"layers":["y","x"],"id":"A"}]"#)); #expect(same(#"{"s":["A",{"n":1},"B",{"n":2}]}"#, #"{"s":["B",{"n":2},"A",{"n":1}]}"#))
        #expect(!same(#"[{"n":1},{"n":2}]"#, #"[{"n":2},{"n":1}]"#)); #expect(!same(#"{"s":["A",{"n":1},"B",{"n":2}]}"#, #"{"s":["A",{"n":2},"B",{"n":1}]}"#)); #expect(!same("[1]", "[2]"))
    }
    @Test func damagedBackups() async throws {
        let s = try Scratch(), (c, k, _, _) = try setUp(s); try c.workspace.add(sample("One"), to: "Songs"); let b = try await k.make(.manual), good = try Data(contentsOf: b.url)
        #expect(throws: ArchiveError.notAnArchive) { try Backups.open(s.write("half.amvonbackup", good.prefix(good.count / 2))) }
        #expect(throws: ImportError.unreadable("other.amvonbackup")) { try Backups.open(zipped(s, [("a", Data())], "other.amvonbackup")) }
        #expect(throws: ArchiveError.self) { try Backups.open(s.write("evil.amvonbackup", patched(good, "Libraries/Songs/One.pro", "../../../../ngs/One.pro"))) }
        var bad = good; let at = directory(bad) + 16; bad[at] ^= 1 // the first file no longer matches its checksum
        let u = try s.write("bad.amvonbackup", bad), before = try Data(contentsOf: c.workspace.librariesURL.appendingPathComponent("Songs/One.pro")), f = try Backups.open(u)
        let r = await k.restore(f, parts: ["Libraries"]); #expect(r.count(.failed) == 1, "\(r.text)"); #expect(try Data(contentsOf: c.workspace.librariesURL.appendingPathComponent("Songs/One.pro")) == before)
        try s.write("Workspace/Backups/Workspace/junk.amvonbackup", "x"); await k.refresh(); #expect(k.files.count == 2)
    }
}
