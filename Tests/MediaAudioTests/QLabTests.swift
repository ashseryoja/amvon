import Testing
import AppKit
import Core
@testable import MediaAudio

/// Stands in for the objects of a QLab workspace: a class name and properties.
final class FakeCue: NSObject, NSCoding {
    let values: [String: Any]
    init(_ v: [String: Any]) { values = v }
    required init?(coder: NSCoder) { nil }
    func encode(with c: NSCoder) { for (k, v) in values { switch v { case let n as Int: c.encode(n, forKey: k); case let n as Double: c.encode(n, forKey: k); case let b as Bool: c.encode(b, forKey: k); default: c.encode(v, forKey: k) } } }
}
/// Workspaces in the shape QLab stores them, made here from nothing.
enum FakeQLab {
    static func archive(_ o: Any) -> Data {
        let a = NSKeyedArchiver(requiringSecureCoding: false); a.outputFormat = .binary
        a.encode(o, forKey: "root"); a.finishEncoding(); return a.encodedData
    }
    static func make(_ kind: String, _ v: [String: Any]) -> FakeCue {
        let type: AnyClass = NSClassFromString("AmvonFake\(kind)") ?? { let c: AnyClass = objc_allocateClassPair(FakeCue.self, "AmvonFake\(kind)", 0)!; objc_registerClassPair(c); NSKeyedArchiver.setClassName(kind, for: c); return c }()
        // One class cannot have several names in one archive, so each kind of cue is a class made on the spot.
        let o = FakeCue(v); object_setClass(o, type); return o
    }
    static func sound(_ file: String, name: String = "", _ extra: [String: Any] = [:]) -> FakeCue {
        make("AudioCue", ["uniqueID": UUID().uuidString, "name": name, "fileTarget": make("F53Alias", ["relativePath": "audio/\(file)", "lastKnownPath": "/nowhere/audio/\(file)"]), "startTime": 0.0, "endTime": 30.0, "lastSeenFileDuration": 30.0,
            "levels": make("AudioLevelMatrix", ["entries": [0: make("AudioLevelKnobs", ["row": 0, "column": 0, "initialLevel": 0.5]), 9: make("AudioLevelKnobs", ["row": 0, "column": 1, "initialLevel": 1.0])] as NSDictionary])].merging(extra) { $1 })
    }
    static func fade(_ to: Double = 0.003) -> FakeCue { make("FadeCue", ["uniqueID": UUID().uuidString, "duration": 1.5]) }
    static func start(_ id: String) -> FakeCue { make("StartCue", ["uniqueID": UUID().uuidString, "cueTargetUniqueID": id]) }
    static func group(_ name: String, _ cues: [FakeCue], _ extra: [String: Any] = [:]) -> FakeCue { make("GroupCue", ["uniqueID": UUID().uuidString, "name": name, "cues": cues, "groupMode": 6].merging(extra) { $1 }) }
    static func workspace(_ cues: [FakeCue], in folder: URL) throws -> URL {
        let u = folder.appendingPathComponent("show.qlab5"), list = group("", [group("Main list", cues, ["groupMode": 0])], ["groupMode": 0])
        try archive(["workspaceName": "show", "cueLists": archive(list)] as NSDictionary).write(to: u); return u
    }
}

@Suite @MainActor struct QLabTests {
    @Test func groupsBecomePlaylists() throws {
        let f = Make.folder(); defer { try? FileManager.default.removeItem(at: f) }
        try FileManager.default.createDirectory(at: f.appendingPathComponent("audio"), withIntermediateDirectories: true)
        for n in ["a", "b", "c", "d"] { try Make.tone(f.appendingPathComponent("audio/\(n).wav"), seconds: 0.2) }
        let first = FakeQLab.sound("a.wav", ["uniqueID": "FIRST"]), key = FakeQLab.make("F53HotKey", ["QLActionKeyKeyCode": 18, "QLActionKeyCommand": true, "QLActionKeyShift": false])
        let u = try FakeQLab.workspace([
            FakeQLab.group("Background", [first, FakeQLab.sound("b.wav", name: "Bright", ["startTime": 2.0, "endTime": 9.0]), FakeQLab.start("FIRST")]),
            FakeQLab.group("Entrances", (1...3).map { n in FakeQLab.group("in \(n)", [FakeQLab.fade(), FakeQLab.sound("\(["a", "b", "c"][n - 1]).wav"), FakeQLab.fade()], ["groupMode": 1]) }, ["groupMode": 1, "useHotKey": true, "hotKey": key]),
            FakeQLab.group("Song", [FakeQLab.fade(), FakeQLab.sound("d.wav"), FakeQLab.start("FIRST")], ["groupMode": 1]),
            FakeQLab.group("Breaks", [FakeQLab.sound("c.wav"), FakeQLab.sound("gone.wav")], ["playlistShuffle": true, "playlistCrossfade": true, "playlistCrossfadeDuration": 4.0]),
            FakeQLab.group("Lights", [FakeQLab.make("LightCue", ["uniqueID": "L"])]),
            FakeQLab.sound("d.wav"),
        ], in: f)
        let p = try QLabFile.read(u)
        #expect(p.map(\.name) == ["Background", "Entrances", "Song", "Breaks", "Main list"])
        #expect(p.map(\.rules.ending) == [.next, .back, .back, .next, .stop]); #expect(p.map(\.items.count) == [2, 3, 1, 2, 1])
        #expect(p[0].repeats && !p[0].shuffles && p[0].rules.crossfade == 0, "a start cue at the end means over again")
        #expect(p[0].items.map(\.name) == ["a", "Bright"]); #expect(p[0].items[1].inPoint == 2 && p[0].items[1].outPoint == 9 && p[0].items[0].outPoint == nil && p[0].items[0].volume == 0.5)
        #expect(p[0].items[0].path == f.appendingPathComponent("audio/a.wav").standardizedFileURL.path, "the file beside the workspace, not the old place")
        #expect(p[1].shuffles && p[1].rules.fade == 1.5 && p[1].rules.shortcut == KeyShortcut(18, .command))
        #expect(p[3].shuffles && !p[3].repeats && p[3].rules.crossfade == 4 && p[3].items[1].path == "/nowhere/audio/gone.wav", "a lost file keeps its place, to be found again")
    }
    @Test func importAddsThem() async throws {
        let b = Bench(), u = try FakeQLab.workspace([FakeQLab.group("Back", [FakeQLab.sound("a.wav"), FakeQLab.sound("b.wav")]), FakeQLab.group("In", [FakeQLab.fade(), FakeQLab.sound("c.wav"), FakeQLab.fade()])], in: b.root), model = b.module.dj!
        await model.importQLab(u); #expect(b.library.djPlaylists.map(\.name) == ["Back", "In"] && b.library.djPlaylists.map { $0.dj?.shortcut?.title } == ["⌃1", "⌃2"]); #expect(b.context.ui.notices.current?.isError == false)
    }
    /// Two dictionaries, each the key of the other: read as empty and not round and round.
    @Test func keysThatLeadInACircle() throws {
        let circle: [UInt8] = Array("bplist00".utf8) + [0xD1, 1, 1, 0xD1, 0, 0] + [8, 11] + [0, 0, 0, 0, 0, 0, 1, 1] + [0, 0, 0, 0, 0, 0, 0, 2] + [0, 0, 0, 0, 0, 0, 0, 0] + [0, 0, 0, 0, 0, 0, 0, 14]
        let list = try #require(BinaryList(Data(circle)))
        for i in 0...1 { guard case .map(let m)? = list.object(i) else { Issue.record("no dictionary"); continue }; #expect(m.isEmpty) }
    }
    @Test func brokenFilesAreRefused() throws {
        let f = Make.folder(); defer { try? FileManager.default.removeItem(at: f) }
        let good = try Data(contentsOf: FakeQLab.workspace([FakeQLab.sound("a.wav")], in: f)), u = f.appendingPathComponent("bad.qlab5")
        for d in [Data(), Data("hello".utf8), Data("bplist00".utf8) + Data(count: 60), good.prefix(good.count / 2), FakeQLab.archive(["other": 1] as NSDictionary)] { try d.write(to: u); #expect(throws: QLabFile.Failure.self) { try QLabFile.read(u) } }
        // Damage anywhere must end in an error or in fewer cues, never in a crash.
        var r = SystemRandomNumberGenerator()
        for _ in 0..<400 { var d = [UInt8](good); for _ in 0..<4 { d[Int.random(in: 0..<d.count, using: &r)] = UInt8.random(in: 0...255, using: &r) }; try Data(d).write(to: u); _ = try? QLabFile.read(u) }
        try FakeQLab.archive(["cueLists": FakeQLab.archive(FakeQLab.group("Empty", []))] as NSDictionary).write(to: u); #expect(throws: QLabFile.Failure.noSound) { try QLabFile.read(u) }
    }
    /// The user's own workspace, only when asked for: AMVON_QLAB=<file>. Prints counts, never names. AMVON_LIBRARY=<copy of a workspace> takes it in, and AMVON_EVENING=1 plays it.
    @Test(.enabled(if: ProcessInfo.processInfo.environment["AMVON_QLAB"] != nil)) func realWorkspace() async throws {
        let env = ProcessInfo.processInfo.environment, file = URL(fileURLWithPath: env["AMVON_QLAB"]!), p = try QLabFile.read(file)
        for l in p { print("QLAB", l.rules.ending, "tracks", l.items.count, "found", l.items.count { FileManager.default.fileExists(atPath: $0.path) }, "random", l.shuffles, "again", l.repeats, "fade", l.rules.fade, "cut", l.items.count { $0.inPoint > 0 || $0.outPoint != nil }) }
        guard let to = env["AMVON_LIBRARY"] else { return }
        let b = Bench(workspace: URL(fileURLWithPath: to)), before = b.library.djPlaylists.count; await b.module.dj!.importQLab(file); b.context.workspace.media.save(); #expect(b.library.djPlaylists.count == before + p.count)
        guard env["AMVON_EVENING"] != nil else { return }
        // The evening itself, silently: background, an entrance, and the background again from its place.
        guard let back = b.library.djPlaylists.first(where: { $0.dj?.ending == .next }), let one = b.library.djPlaylists.first(where: { $0.dj?.ending == .back }) else { return }
        for round in 1...2 {
            b.engine.dj.press(back.id); #expect(await soon { b.engine.dj.current == back.id && b.engine.sound?.phase == .playing }); await pause(2); let player = b.engine.sound, name = b.live.audio?.item.name
            b.engine.dj.press(one.id); #expect(await soon { b.engine.dj.current == one.id && b.engine.sound?.phase == .playing }); let t = hostNow(); #expect(await soon { player?.phase == .paused }); let place = player!.position, lasts = b.engine.audio.end
            #expect(await soon(lasts + 5) { b.engine.dj.current == back.id }); let took = hostNow() - t; #expect(b.engine.sound === player && b.live.audio?.item.name == name); await pause(0.5); let now = player!.position
            #expect(now > place && now < place + 1.5); print("QLAB round", round, "left at", place, "entrance", took, "of", lasts, "goes on at", now); b.engine.dj.stop(); await pause(0.3)
        }
    }
}
