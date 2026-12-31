import Testing
import AppKit
import SwiftUI
import Core
import Render
@testable import MediaAudio

/// What can be done with the lists of media and music: choosing, looking for, changing, and taking it back.
@Suite(.serialized) @MainActor struct ListTests {
    private func items(_ n: Int, _ k: MediaItem.Kind = .audio, in b: Bench) -> [MediaItem] { (0..<n).map { i in let u = b.file("\(i).wav"); FileManager.default.createFile(atPath: u.path, contents: Data([UInt8(i)])); return b.item(u, k) } }
    /// A step of undo ends when the loop of the app comes round, and it does that only while something waits in it.
    private func settle(_ b: Bench) { for _ in 0..<100 { Timer.scheduledTimer(withTimeInterval: 0.001, repeats: false) { _ in }; RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.01)); if b.context.undo.lists.groupingLevel == 0 { return } } }

    // MARK: Undo
    @Test func everyChangeOfTheListsIsTakenBack() async throws {
        let b = Bench(), a = items(3, .video, in: b), p = b.bin(a), l = b.library, undo = b.context.undo; settle(b)
        func back(_ name: String, _ change: () -> Void) {
            let was = l.all; change(); settle(b); #expect(l.all != was, "\(name) does something")
            #expect(undo.lists.undoActionName == name); undo.undo(with: nil); settle(b); #expect(l.all == was, "\(name) is taken back")
        }
        back("Remove from bin") { l.remove([a[1].id]) }
        back("Move media") { l.move([a[2].id], to: p, before: a[0].id) }
        back("Duplicate media") { l.duplicate([a[0].id]) }
        back("New playlist") { l.addPlaylist("Second", audio: false) }
        back("Rename playlist") { l.change(playlist: p, "Rename playlist") { $0.name = "Other" } }
        back("Delete playlist") { l.removePlaylist(p) }
        back("Add input") { l.addInput("Camera", device: "x") }
        back("Change media") { l.change([a[0].id]) { $0.isForeground = true } }
        let was = l.all; await l.add([b.file("0.wav"), b.file("1.wav")], to: nil); settle(b); #expect(l.all.count == was.count + 1)
        undo.undo(with: nil); #expect(l.all == was, "files and the playlist made for them go together")
    }
    @Test func whatIsDraggedIsOneStep() {
        let b = Bench(), a = items(1, .video, in: b); b.bin(a); settle(b)
        for v in [0.9, 0.7, 0.4] { b.library.change([a[0].id]) { $0.volume = v }; settle(b) }
        b.library.change([a[0].id], "Delete marker") { $0.settings.markers = [] }
        #expect(b.library.item(a[0].id)?.volume == 0.4)
        b.context.undo.undo(with: nil); #expect(b.library.item(a[0].id)?.volume == 1)
    }
    @Test func theMessageTakesBackTheSameAsTheKeys() throws {
        let b = Bench(), a = items(3, in: b); b.bin(a, audio: true); settle(b)
        b.engine.remove([a[0].id, a[1].id]); settle(b); #expect(b.library.all[0].items.count == 1)
        let n = try #require(b.context.ui.notices.current); #expect(n.text == "Removed 2 tracks. The files stay on disk.")
        n.action?(); settle(b); #expect(b.library.all[0].items.map(\.id) == a.map(\.id)); #expect(b.context.ui.notices.current == nil)
        b.engine.remove([a[0].id]); settle(b); #expect(b.context.ui.notices.current != nil)
        b.context.undo.undo(with: nil); settle(b); #expect(b.context.ui.notices.current == nil, "after the keys there is nothing left to take back"); #expect(b.library.all[0].items.count == 3)
    }

    // MARK: Folders
    @Test func foldersAreRenamedAndDissolved() {
        let b = Bench(), l = b.library, p = l.addPlaylist("A", audio: false, folder: "Events"), q = l.addPlaylist("B", audio: true, folder: "Events")
        l.renameFolder("Events", to: "Camp", audio: false); #expect(l.folders(audio: false) == ["Camp"]); #expect(l.all.first { $0.id == q }?.folder == "Events", "the folders of the music are others")
        l.renameFolder("Camp", to: nil, audio: false); #expect(l.folders(audio: false).isEmpty); #expect(l.all.contains { $0.id == p }, "its playlists stay")
    }
    @Test func aPlaylistCanGoLast() {
        let b = Bench(), l = b.library, ids = ["A", "B", "C"].map { l.addPlaylist($0, audio: false) }
        l.movePlaylist(ids[0], before: nil); #expect(l.all.map(\.name) == ["B", "C", "A"])
        l.movePlaylist(ids[2], before: ids[1], folder: "Events"); #expect(l.all.map(\.name) == ["C", "B", "A"]); #expect(l.all[0].folder == "Events")
        l.movePlaylist(ids[1], before: ids[1]); #expect(l.all.map(\.name) == ["C", "B", "A"], "dropped on itself it stays")
    }

    // MARK: Choosing
    @Test func shiftWithoutAStartChoosesAndNeverPlays() {
        let b = Bench(), a = items(5, in: b), m = BinModel()
        #expect(!m.click(a[2], in: a, .shift)); #expect(m.selection == [a[2].id])
        #expect(!m.click(a[4], in: a, .shift)); #expect(m.selection == Set(a[2...4].map(\.id)))
        #expect(!m.click(a[0], in: a, .command)); #expect(m.selection.count == 4)
        #expect(m.click(a[1], in: a, [])); #expect(m.selection == [a[1].id])
    }
    @Test func anotherPlaylistStartsAfresh() {
        let b = Bench(), a = items(3, in: b); var kept: [UUID?] = []; let m = BinModel(UUID()) { kept.append($0) }, next = UUID()
        _ = m.click(a[0], in: a, []); m.search = "abc"; m.open(next)
        #expect(m.playlist == next && m.selection.isEmpty && m.search.isEmpty && m.anchor == nil); #expect(kept == [next])
    }
    @Test func arrowsGoByRows() {
        let b = Bench(), a = items(8, .video, in: b), m = BinModel(); var played: [UUID] = [], removed: Set<UUID> = []
        // Three in a row: 0 1 2 / 3 4 5 / 6 7
        func press(_ k: ListKeys.Key, _ extends: Bool = false) -> Int? { m.press(k, extends: extends, in: a, columns: 3) { played.append($0.id) } remove: { removed = $0 }; return a.firstIndex { $0.id == m.head } }
        #expect(press(.down) == 0, "the first key chooses the first item"); #expect(press(.right) == 1); #expect(press(.down) == 4); #expect(press(.up) == 1); #expect(press(.up) == 1)
        #expect(press(.right) == 2); #expect(press(.down) == 5); #expect(press(.down) == 7, "the last row is shorter"); #expect(press(.down) == 7); #expect(press(.right) == 7)
        #expect(press(.left, true) == 6); #expect(m.selection == Set(a[6...7].map(\.id))); #expect(m.reached == a[6].id)
        _ = press(.open); #expect(played == [a[6].id])
        _ = press(.delete); #expect(removed == Set(a[6...7].map(\.id))); #expect(m.selection == [a[5].id], "the keys go on beside the gap")
        _ = press(.all); #expect(m.selection.count == 8); _ = press(.leave); #expect(m.selection.isEmpty)
        _ = press(.open); #expect(played.count == 1, "nothing chosen, nothing played")
    }
    @Test func theLastOpenPlaylistComesBack() {
        let b = Bench(), p = b.bin(items(1, .video, in: b)), s = b.bin(items(1, in: b), audio: true)
        b.module.media.open(p); b.module.audio.open(s); b.engine.settings.value.closedFolders = ["Events"]; b.context.saveAll()
        let again = Bench(workspace: b.context.workspace.root)
        #expect(again.module.media.playlist == p && again.module.audio.playlist == s); #expect(again.engine.settings.value.closedFolders == ["Events"])
    }
    @Test func editTakesTheListUsedLast() async throws {
        let b = Bench(), v = items(1, .video, in: b), a = items(2, in: b); b.bin(v); let p = b.bin(a, audio: true); b.library.change(playlist: p) { $0.dj = DJRules() }
        #expect(b.module.chosen == nil)
        b.module.media.choose(v[0].id); #expect(b.module.chosen == v[0].id)
        try await Task.sleep(nanoseconds: 2_000_000); b.module.dj!.bin.choose(a[1].id); #expect(b.module.chosen == a[1].id, "the tracks of the DJ count as well")
        b.module.dj!.bin.clear(); #expect(b.module.chosen == v[0].id)
    }

    // MARK: After this track
    @Test func whatWaitsPlaysFirstEvenAfterALoop() async throws {
        let b = Bench(); for (n, s) in [("a", 1.2), ("b", 3.0), ("c", 3.0)] { try Make.tone(b.file("\(n).wav"), seconds: s, level: 0.1) }
        let a = ["a", "b", "c"].map { b.item(b.file("\($0).wav"), .audio) { $0.playback = .loop } }; b.bin(a, audio: true)
        #expect(!b.engine.hasTrack, "nothing plays, so there is nothing to wait for")
        b.engine.play(a[0]); #expect(await soon { b.engine.sound?.phase == .playing }); #expect(b.engine.hasTrack)
        b.engine.queue([a[2].id]); b.engine.queue([a[2].id]); #expect(b.engine.upNext == [a[2].id], "once is enough")
        #expect(await soon(6) { b.live.audio?.item.id == a[2].id }, "the loop ends for it"); #expect(b.engine.upNext.isEmpty)
        b.engine.queue([a[0].id, a[1].id]); b.engine.unqueue([a[0].id]); b.engine.step(1, on: .audio); #expect(b.live.audio?.item.id == a[1].id)
        b.engine.queue([a[0].id]); b.library.remove([a[0].id]); #expect(b.engine.upNext.isEmpty, "a track that is gone does not wait")
    }

    // MARK: Room
    @Test func aNarrowPanelKeepsWhatIsNeededMost() {
        let all = HeaderRoom(900); #expect(all.slider && all.length && all.transition && all.search)
        let some = HeaderRoom(500); #expect(!some.slider && !some.length && some.transition && some.search)
        let few = HeaderRoom(300); #expect(!few.slider && !few.length && !few.transition && !few.search)
        #expect(!HeaderRoom(500, missing: true).transition, "missing files need room too")
    }
}
