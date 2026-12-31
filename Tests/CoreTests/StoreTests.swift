import Foundation
import ProFormat
import Testing
@testable import Core

/// Lists survive other versions of Amvon, damage, and being changed while something is taken back.
@Suite(.serialized) @MainActor struct StoreTests {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("AmvonStore-\(UUID().uuidString)")
    init() throws { try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true) }
    private func write(_ name: String, _ s: String) throws -> URL { let u = folder.appendingPathComponent(name + ".json"); try Data(s.utf8).write(to: u); return u }
    private func kept(_ name: String) -> [URL] { ((try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []).filter { $0.lastPathComponent.hasPrefix(name + ".json.unreadable") } }
    private func json<T: Encodable>(_ v: T) throws -> Any { try JSONSerialization.jsonObject(with: JSONEncoder().encode(v)) }
    private func text(_ v: Any) throws -> String { String(decoding: try JSONSerialization.data(withJSONObject: v), as: UTF8.self) }

    @Test func missingFieldsGetTheirUsualValues() throws {
        var item = MediaItem(name: "Sky", path: "/a/sky.png", kind: .image); item.volume = 0.4
        var list = MediaPlaylist(name: "Backgrounds"); list.items = [item, MediaItem(name: "Sea", path: "/a/sea.mov", kind: .video)]
        var raw = try json([list]) as! [[String: Any]], items = raw[0]["items"] as! [[String: Any]]
        for k in ["scaling", "isForeground", "markers", "inPoint"] { items[0][k] = nil }
        raw[0]["items"] = items; raw[0]["isAudio"] = nil
        let s = Store<MediaPlaylist>(try write("media", text(raw)))
        #expect(s.items == [list] && kept("media").isEmpty)
    }
    @Test func screensAndLooksKeepWhatTheyHave() throws {
        var screen = ScreenSpec(name: "Main"), look = LookSpec(name: "Service"), part = LookSpec.Screen(); part.layers = [.slide]
        screen.outputs[0].kind = .display(id: 3, name: "Hall"); look.screens = [screen.id: part, UUID(): LookSpec.Screen()]
        var raw = try json([screen]) as! [[String: Any]], outputs = raw[0]["outputs"] as! [[String: Any]]
        outputs[0]["corners"] = nil; outputs[0]["gamma"] = nil; raw[0]["outputs"] = outputs; raw[0]["background"] = nil
        #expect(Store<ScreenSpec>(try write("screens", text(raw))).items == [screen])
        var looks = try json([look]) as! [[String: Any]]; looks[0]["transition"] = nil
        #expect(Store<LookSpec>(try write("looks", text(looks))).items == [look])
    }
    @Test func onlyWhatMakesNoSenseIsLeftOut() throws {
        var macro = MacroSpec(name: "Start"); macro.commands = [.clear(.slide), .nextSlide, .clearAll]
        var raw = try json([macro, MacroSpec(name: "End")]) as! [[String: Any]], c = raw[0]["commands"] as! [Any]
        c.insert(["dance": ["wildly": true]], at: 1); raw[0]["commands"] = c
        let u = try write("macros", text(raw)), s = Store<MacroSpec>(u); var told: [String] = []
        #expect(s.items.map(\.name) == ["Start", "End"] && s.items[0].commands == macro.commands)
        s.onTrouble = { t, f in told.append(t); #expect(f == nil || FileManager.default.fileExists(atPath: f!.path)) }
        #expect(told.count == 1 && told[0].contains("One entry of “Macros”")); #expect(kept("macros").count == 1)
        let all = Store<TimerSpec>(try write("timers", #"[7, "x", {"name": "Break"}]"#)); #expect(all.items.map(\.name) == ["Break"] && kept("timers").count == 1)
    }
    @Test func aDamagedFileIsKeptAndTold() throws {
        let u = try write("props", "{ nonsense"), s = Store<PropSpec>(u, defaults: []); var told: [(String, URL?)] = []
        s.onTrouble = { told.append(($0, $1)) }; #expect(told.count == 1 && s.items.isEmpty)
        s.items = [PropSpec(name: "Logo", slide: Data())]; s.save()
        #expect(try String(contentsOf: #require(told[0].1), encoding: .utf8) == "{ nonsense" && Store<PropSpec>(u).items.count == 1)
    }
    @Test func anUnreadableFileIsNeverOverwritten() throws {
        let u = try write("props", #"[{"id": 1}]"#); chmod(u.path, 0); defer { chmod(u.path, 0o600) }
        let s = Store<PropSpec>(u); var told: [String] = []; s.onTrouble = { t, _ in told.append(t) }
        s.items = [PropSpec(name: "Logo", slide: Data())]; s.save(); chmod(u.path, 0o600)
        #expect(told.count == 1); #expect(try String(contentsOf: u, encoding: .utf8) == #"[{"id": 1}]"#)
    }
    @Test func failedSavesAreToldOnce() throws {
        let ws = Workspace(root: folder.appendingPathComponent("W")), c = AppContext(workspace: ws), s: Store<Int> = ws.list("numbers", defaults: [1])
        #expect(ws.lists.contains { $0.name == "numbers" } && c.ui.notices.current == nil)
        let settings = ws.root.appendingPathComponent("Settings"); chmod(settings.path, 0o500); defer { chmod(settings.path, 0o700) }
        s.items = [2]; s.save(); let first = try #require(c.ui.notices.current); #expect(first.text.contains("“Numbers” could not be saved"))
        s.items = [3]; s.save(); #expect(c.ui.notices.current?.id == first.id)
        chmod(settings.path, 0o700); ws.saveLists(); #expect(try String(contentsOf: settings.appendingPathComponent("numbers.json"), encoding: .utf8).contains("3"))
    }
    @Test func aSongThatCannotBeSavedIsTold() throws {
        let c = AppContext(workspace: Workspace(root: folder.appendingPathComponent("W"))), d = try c.documents.create(named: "Song", in: c.workspace.libraries[0])
        try Data("someone else".utf8).write(to: d.url); d.edit("Name") { $0.name = "Other" }
        #expect(c.saveAll().map(\.url) == [d.url]); let n = try #require(c.ui.notices.current); #expect(n.text.contains("“Song” is not saved") && n.button == "Open it")
        n.action?(); #expect(c.documents.current === d); #expect(try String(contentsOf: d.url, encoding: .utf8) == "someone else")
    }

    @Test func undoTakesBackOnlyItsOwnChange() {
        let s = Store<Playlist>(folder.appendingPathComponent("lists.json")), hub = UndoHub(), a = Playlist(name: "A"), b = Playlist(name: "B"), c = Playlist(name: "C")
        s.items = [a, b, c]; func settle() { RunLoop.main.run(until: Date().addingTimeInterval(0.01)) }
        s.edit("Delete", hub.lists) { $0.removeAll { $0.id == b.id } }; settle()
        s.items.append(Playlist(name: "Later")); s.items[0].name = "A2" // made elsewhere meanwhile, for example by an import
        #expect(hub.undo(with: nil) && s.items.map(\.name) == ["A2", "B", "C", "Later"]); settle()
        #expect(hub.redo(with: nil) && s.items.map(\.name) == ["A2", "C", "Later"]); settle()
        #expect(hub.undo(with: nil) && s.items.map(\.name) == ["A2", "B", "C", "Later"]); settle()
        s.edit("Move", hub.lists) { $0.swapAt(1, 2) }; settle(); #expect(hub.undo(with: nil) && s.items.map(\.name) == ["A2", "B", "C", "Later"]); settle()
        s.edit("Rename", hub.lists) { $0[2].name = "C2" }; settle(); s.items.removeFirst(); #expect(hub.undo(with: nil) && s.items.map(\.name) == ["B", "C", "Later"]); settle()
        s.edit("Add", hub.lists) { $0.append(a) }; settle(); #expect(hub.undo(with: nil) && s.items.count == 3)
    }
    @Test func whatWasChangedLastIsTakenBackFirst() throws {
        let c = AppContext(workspace: Workspace(root: folder.appendingPathComponent("W"))), d = try c.documents.create(named: "Song", in: c.workspace.libraries[0]), lists = c.workspace.playlists
        func settle() { RunLoop.main.run(until: Date().addingTimeInterval(0.01)) }
        d.edit("One") { $0.name = "1" }; settle(); lists.edit("Add", c.undo.lists) { $0.append(Playlist(name: "P")) }; settle(); d.edit("Two") { $0.name = "2" }; settle()
        func state() -> String { "\(d.content.name)\(lists.items.count)" }
        #expect(state() == "21"); var seen: [String] = []
        while c.undo.undo(with: d.undo) { settle(); seen.append(state()) }; #expect(seen == ["11", "10", "Song0"])
        seen = []; while c.undo.redo(with: d.undo) { settle(); seen.append(state()) }; #expect(seen == ["10", "11", "21"])
    }
    @Test func filesAreRecognisedByWhatMacOSKnows() throws {
        func kind(_ n: String) -> MediaItem.Kind? { MediaItem.Kind.of(URL(fileURLWithPath: "/nowhere/" + n)) }
        #expect(kind("a.png") == .image && kind("a.HEIC") == .image && kind("a.pdf") == .image && kind("a.mov") == .video && kind("a.mp3") == .audio && kind("a.txt") == nil && kind("a") == nil)
        #expect(MediaItem(file: URL(fileURLWithPath: "/a/Song.mp3"))?.playback == .stop && MediaItem(file: URL(fileURLWithPath: "/a/Sky.png"))?.name == "Sky")
        let c = AppContext(workspace: Workspace(root: folder.appendingPathComponent("W"))); c.workspace.copiesMedia = true
        #expect(c.mediaItem(adding: folder.appendingPathComponent("gone.png")) == nil && c.ui.notices.current?.text.contains("could not be added") == true)
    }
}
