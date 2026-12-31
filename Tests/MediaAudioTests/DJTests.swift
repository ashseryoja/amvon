import Testing
import AppKit
import Carbon.HIToolbox
import Core
@testable import MediaAudio

/// Tones made once and copied: making thirty seconds of sound takes longer than most of these tests.
/// They are made in the background, because tests that measure gaps in the sound may run at the same moment.
@MainActor private var tones: [Double: Task<URL, Error>] = [:]
@MainActor private func tone(_ u: URL, _ seconds: Double) async throws {
    let made = tones[seconds] ?? Task.detached { let t = Make.folder().appendingPathComponent("tone.wav"); try Make.tone(t, seconds: seconds, level: 0.2); return t }
    tones[seconds] = made
    let t = try await made.value
    try? FileManager.default.removeItem(at: u); try FileManager.default.copyItem(at: t, to: u)
}

/// The DJ panel with real players and silent output.
/// One after the other: sixteen more players at once would upset the tests that measure gaps in the sound.
@Suite(.serialized) @MainActor struct DJTests {
    /// A long background, and short entrances.
    @MainActor private struct Desk {
        let b: Bench; var background: UUID, entrance: UUID
        var dj: DJ { b.engine.dj }
        var sound: MediaPlayback? { b.engine.sound }
        var playing: String? { b.live.audio?.item.name }
        init(entrances: Int = 3, length: Double = 0.7, _ change: (inout DJRules, inout DJRules) -> Void = { _, _ in }) async throws {
            var back = DJRules(.next), one = DJRules(.back); back.fade = 0.2; back.crossfade = 0.2; one.fade = 0.2; change(&back, &one)
            let b = Bench()
            self.b = b
            func tracks(_ n: String, _ count: Int, _ s: Double) async throws -> [MediaItem] { var out: [MediaItem] = []; for k in 1...count { let u = b.file("\(n) \(k).wav"); try await tone(u, s); out.append(b.item(u, .audio)) }; return out }
            background = b.library.addDJ("Background", back, shuffles: false, items: try await tracks("back", 3, 30))
            entrance = b.library.addDJ("Entrance", one, items: try await tracks("in", entrances, length))
        }
        func runs(_ name: String) async -> Bool { await soon { playing?.hasPrefix(name) == true && sound?.phase == .playing } }
    }

    @Test func entranceGivesTheMusicBackWhereItWas() async throws {
        let d = try await Desk()
        #expect(d.b.context.commands.run(.playlist(d.background, .press))); #expect(await d.runs("back 1")); await pause(0.8)
        let stamp = d.b.live.audio?.stamp, player = d.sound
        d.dj.press(d.entrance)
        #expect(d.playing?.hasPrefix("in ") == true && d.dj.current == d.entrance && d.dj.held?.playlist == d.background)
        #expect(await d.runs("in ")); #expect(await soon { player?.phase == .paused }, "it falls silent and waits"); let place = player!.position
        #expect(place > 0.7 && place < 3)
        #expect(await soon { d.dj.current == d.background }); #expect(d.b.live.audio?.stamp == stamp && d.sound === player, "the same player, not the file from the start")
        #expect(await d.runs("back 1")); #expect(player!.position >= place - 0.02 && player!.position < place + 0.6, "from \(place), now \(player!.position)")
        #expect(d.dj.held == nil); #expect(await soon { player!.fadeLevel == 1 }); let p = player!.position; await pause(0.3); #expect(player!.position > p)
    }
    /// Watches the end of an entrance: how loud it and the music before are, moment by moment.
    private func ending(_ d: Desk) async -> [(track: Double, music: Double, left: Double)] {
        let track = d.sound!, music = d.dj.held?.playback; var seen: [(Double, Double, Double)] = []
        #expect(await soon(8) { if track.phase == .playing { seen.append((track.fadeLevel, music?.isPlaying == true ? music!.fadeLevel : 0, track.remaining ?? 0)) }; return d.sound !== track && track.fadeLevel == 0 || d.b.live.audio == nil })
        return seen
    }
    @Test func theMusicComesBackAsSmoothlyAsItLeft() async throws {
        let d = try await Desk(length: 2.5) { $1.fade = 0.8; $1.crossfade = 0 }, held = { d.dj.held?.playback }
        d.dj.press(d.background); #expect(await d.runs("back 1")); let music = d.sound!
        d.dj.press(d.entrance); #expect(await d.runs("in ")); #expect(await soon { held()?.phase == .paused })
        let seen = await ending(d), both = seen.filter { $0.track > 0.05 && $0.track < 0.95 && $0.music > 0.05 }
        #expect(both.count > 10 && both.allSatisfy { abs($0.track + $0.music - 1) < 0.1 }, "one rises while the other falls")
        #expect(seen.filter { $0.left > 0.9 }.allSatisfy { $0.track == 1 }, "but not before the end"); #expect((seen.last?.track ?? 1) < 0.15, "nothing is cut off")
        #expect(await soon { music.fadeLevel == 1 }); #expect(d.sound === music && music.phase == .playing)
    }
    @Test func aShortTrackFadesInTheTimeItHas() async throws {
        let d = try await Desk(length: 0.8) { $1.fade = 3 }
        d.dj.press(d.background); #expect(await d.runs("back 1")); let music = d.sound!; d.dj.press(d.entrance); #expect(await d.runs("in "))
        let seen = await ending(d); #expect(seen.contains { $0.track == 1 }, "its first half is loud"); #expect((seen.last?.track ?? 1) < 0.3, "it is silent when its file is over"); #expect(d.sound === music && music.isPlaying)
    }
    @Test func withoutMusicToReturnTheTrackEndsAsRecorded() async throws {
        let d = try await Desk(length: 1.2) { $1.fade = 0.5 }
        d.dj.press(d.entrance); #expect(await d.runs("in ")); #expect(await ending(d).filter { $0.left > 0.05 }.allSatisfy { $0.track == 1 }, "nothing played before")
        d.dj.press(d.background); #expect(await d.runs("back 1")); d.b.engine.perform(.pause, on: .audio); d.dj.press(d.entrance); #expect(await d.runs("in "))
        #expect(await ending(d).filter { $0.left > 0.05 }.allSatisfy { $0.track == 1 }, "paused music stays silent"); #expect(d.sound?.phase == .paused && d.dj.current == d.background)
    }
    @Test func pressedAgainItEndsEarly() async throws {
        let d = try await Desk(length: 20)
        d.dj.press(d.background); #expect(await d.runs("back 1")); d.dj.press(d.entrance); #expect(await d.runs("in "))
        d.dj.press(d.entrance); #expect(d.dj.current == d.background && d.playing == "back 1", "the entrance key brings the music back")
        #expect(await d.runs("back")); d.dj.press(d.entrance); #expect(await d.runs("in "))
        d.dj.press(d.background); #expect(d.dj.current == d.background && d.dj.held == nil && d.playing == "back 1", "and so does its own key")
        #expect(await d.runs("back")); d.dj.press(d.background); #expect(d.b.live.audio == nil && d.dj.current == nil, "background pressed again fades out")
    }
    @Test func anotherEntranceKeepsTheMusicWaiting() async throws {
        let d = try await Desk(length: 20) { $1.again = .another }
        d.dj.press(d.background); #expect(await d.runs("back 1")); await pause(0.3); let player = d.sound
        d.dj.press(d.entrance); let first = d.playing; #expect(await d.runs("in "))
        d.dj.press(d.entrance); #expect(d.playing != first && d.playing?.hasPrefix("in ") == true && d.dj.held?.playback === player, "another track, the same music waits")
        d.b.engine.step(1, on: .audio); #expect(d.dj.current == d.entrance && d.dj.held?.playback === player, "the next track button too")
        d.dj.goBack(); #expect(d.sound === player && d.dj.current == d.background)
    }
    @Test func anythingElseThatPlaysComesBackToo() async throws {
        let d = try await Desk(), u = d.b.file("hymn.wav"); try await tone(u, 20)
        let i = d.b.item(u, .audio) { $0.playback = .stop }; d.b.bin([i], audio: true); d.b.engine.play(i); #expect(await d.runs("hymn")); let player = d.sound
        d.dj.press(d.entrance); #expect(d.dj.held?.playlist == nil && d.dj.held != nil); #expect(await soon { d.playing == "hymn" }); #expect(d.sound === player && d.dj.current == nil)
    }
    @Test func silenceAndPausesStayAsTheyWere() async throws {
        let d = try await Desk()
        d.dj.press(d.entrance); #expect(d.dj.held == nil); #expect(await d.runs("in ")); #expect(await soon { d.b.live.audio == nil }, "nothing played before, so nothing plays after"); #expect(d.dj.current == nil)
        d.dj.press(d.background); #expect(await d.runs("back 1")); d.b.engine.perform(.pause, on: .audio); #expect(d.sound?.phase == .paused)
        d.dj.press(d.entrance); #expect(await soon { d.dj.current == d.background }); await pause(0.2); #expect(d.sound?.phase == .paused, "paused before, paused after")
        d.dj.press(d.background); #expect(await d.runs("back 1"), "its key goes on after a pause")
    }
    @Test func somethingElseTakesOver() async throws {
        let d = try await Desk(length: 20)
        d.dj.press(d.background); #expect(await d.runs("back 1")); d.dj.press(d.entrance); #expect(await d.runs("in "))
        d.b.context.commands.run(.clear(.audio)); #expect(d.dj.held == nil && d.dj.current == nil && d.b.live.audio == nil)
        d.dj.press(d.background); d.dj.press(d.entrance); let u = d.b.file("hymn.wav"); try await tone(u, 20); d.b.context.commands.run(.audio(d.b.item(u, .audio)))
        #expect(d.dj.held == nil && d.dj.current == nil && d.playing == "hymn"); await pause(0.6); #expect(d.playing == "hymn")
    }
    @Test func backgroundPlaysOnByItself() async throws {
        let d = try await Desk { b, _ in b.crossfade = 0.3 }
        for (n, i) in d.b.library.all.first(where: { $0.id == d.background })!.items.enumerated() { try await tone(URL(fileURLWithPath: i.path), 0.9 + Double(n) / 10) }
        d.dj.press(d.background); var seen: [String] = []
        #expect(await soon(8) { if let p = d.playing, p != seen.last { seen.append(p) }; return seen.count == 4 }); #expect(seen == ["back 1", "back 2", "back 3", "back 1"], "in order, and over again")
        d.b.library.change(playlist: d.background) { $0.repeats = nil }
        #expect(await soon(8) { d.b.live.audio == nil }, "without repeating it ends"); #expect(d.dj.current == nil)
    }
    @Test func randomIsFair() async throws {
        let d = try await Desk(entrances: 5), list = d.b.library.all.first { $0.id == d.entrance }!; var last: UUID?, rounds: [[UUID]] = []
        for _ in 0..<6 { var r: [UUID] = []; for _ in 0..<5 { let t = d.b.library.pick(from: list, after: last, wraps: true)!; #expect(t.id != last, "never twice in a row"); d.b.library.markPlayed(t.id, in: list.id); last = t.id; r.append(t.id) }; rounds.append(r) }
        for r in rounds { #expect(Set(r).count == 5, "every track once before any comes again") }
        #expect(Set(rounds).count > 1, "and in a different order")
    }
    @Test func onlyTheStart() async throws {
        let d = try await Desk(length: 20) { $1.longest = 0.8; $1.fade = 0.3 }
        d.dj.press(d.background); #expect(await d.runs("back 1")); d.dj.press(d.entrance); #expect(await d.runs("in ")); let t = hostNow()
        #expect(abs((d.b.engine.audio.end) - 0.8) < 0.01, "the time left counts to the cut")
        #expect(await soon { d.dj.current == d.background }); #expect(hostNow() - t < 0.8, "the music before comes in while the cut track fades")
        #expect(await d.runs("back 1"))
    }
    @Test func goesOnWhereItWasLeft() async throws {
        let d = try await Desk(length: 20) { b, _ in b.resumes = true }
        d.dj.start(d.background, track: d.b.library.all.first { $0.id == d.background }!.items[1].id); #expect(await d.runs("back 2")); d.b.engine.perform(.seek(12), on: .audio)
        #expect(await soon { (d.sound?.position ?? 0) > 12.1 }); d.dj.stop(); await pause(0.4)
        d.dj.press(d.background); #expect(d.playing == "back 2"); #expect(await d.runs("back 2")); #expect(abs((d.sound?.position ?? 0) - 12.2) < 0.4)
        d.b.library.change(playlist: d.background) { $0.dj?.resumes = false }; d.dj.stop(); d.dj.press(d.background); #expect(d.playing == "back 1", "otherwise from the top")
    }
    @Test func badFilesLeaveNoSilence() async throws {
        let d = try await Desk(entrances: 3), items = d.b.library.all.first { $0.id == d.entrance }!.items
        try FileManager.default.removeItem(atPath: items[0].path); try Data("no sound".utf8).write(to: URL(fileURLWithPath: items[1].path)); d.b.engine.catalog.refresh(items)
        #expect(await soon { d.b.engine.catalog.isMissing(items[0]) })
        d.dj.press(d.background); #expect(await d.runs("back 1"))
        for _ in 0..<3 { d.dj.start(d.entrance); #expect(await d.runs("in 3"), "the only good one") }
        #expect(await soon { d.dj.current == d.background })
        try FileManager.default.removeItem(atPath: items[2].path); d.b.library.change(playlist: d.entrance) { $0.items = [items[1]] }
        d.dj.start(d.entrance); #expect(await soon { d.dj.current == d.background }); #expect(await d.runs("back 1"), "with nothing good, the music before goes on")
        d.b.library.change(playlist: d.entrance) { $0.items = [] }; d.b.context.ui.notices.current = nil; d.dj.press(d.entrance); #expect(d.playing == "back 1" && d.b.context.ui.notices.current != nil, "an empty playlist only says so")
    }
    @Test func musicThatEndsWhileItFadesGoesOnWithTheNext() async throws {
        let d = try await Desk { b, e in e.fade = 0.8; b.crossfade = 0 }
        d.dj.press(d.background); #expect(await d.runs("back 1")); d.b.engine.perform(.seek(29.6), on: .audio); #expect(await soon { (d.sound?.position ?? 0) > 29.65 && d.sound?.phase == .playing })
        d.dj.press(d.entrance); #expect(await soon { d.dj.held?.playback.phase == .ended }); #expect(await soon { d.playing == "back 2" }); #expect(d.dj.current == d.background)
    }
    @Test func rulesAreHeardAtOnce() async throws {
        let d = try await Desk { b, _ in b.volume = 0.5 }
        d.dj.press(d.background); #expect(await d.runs("back 1")); #expect(d.sound?.level == 0.5)
        d.b.library.change(playlist: d.background) { $0.dj?.volume = 0.25; $0.dj?.longest = 10 }; #expect(d.sound?.level == 0.25 && d.sound?.outPoint == 10)
        d.b.library.removePlaylist(d.background); #expect(d.playing == "back 1", "deleting the list does not cut the music")
    }
    @Test func tracksKeepTheirRulesFromMacros() async throws {
        let d = try await Desk(length: 20), track = d.b.library.all.first { $0.id == d.entrance }!.items[1]
        d.dj.press(d.background); #expect(await d.runs("back 1")); d.b.context.commands.run(.audio(track)); #expect(d.playing == "in 2" && d.dj.current == d.entrance && d.dj.held != nil)
        var i = track; i.id = UUID(); d.b.context.commands.run(.audio(i)); #expect(d.dj.current == nil && d.playing == "in 2", "a slide with the same file is not the playlist")
        #expect(d.b.context.commands.run(.playlist(d.background, .play))); #expect(d.b.context.commands.run(.playlist(d.background, .play))); #expect(d.dj.current == d.background, "play never stops")
        #expect(!d.b.context.commands.run(.playlist(UUID(), .press)))
        #expect(d.b.library.playlists(audio: true).isEmpty && d.b.library.djPlaylists.count == 2, "the audio bin does not list them")
    }

    // MARK: Shortcuts
    @Test func shortcuts() async throws {
        let d = try await Desk(length: 20), keys = d.b.module.dj!.keys, one = KeyShortcut(kVK_ANSI_1, .control), two = KeyShortcut(kVK_ANSI_2, .control)
        #expect(keys.free() == one); d.b.library.change(playlist: d.background) { $0.dj?.shortcut = one }; #expect(keys.free() == two)
        d.b.context.ui.addMenu("View", "Something", key: "2", modifiers: .control) {}; #expect(keys.free()?.title == "⌃3"); d.b.library.change(playlist: d.entrance) { $0.dj?.shortcut = KeyShortcut(kVK_F9, []) }
        #expect(keys.trigger(one)); #expect(d.playing == "back 1"); #expect(keys.trigger(one, isRepeat: true)); #expect(d.playing == "back 1", "holding a key counts once")
        #expect(await d.runs("back 1")); #expect(keys.trigger(KeyShortcut(kVK_F9, []))); #expect(d.dj.current == d.entrance); #expect(!keys.trigger(KeyShortcut(kVK_F10, [])))
        #expect(keys.trigger(d.b.engine.settings.value.djKeys["stop"]!)); #expect(d.b.live.audio == nil && d.dj.held == nil)
        #expect(keys.user(of: one) == "Background" && keys.user(of: one, except: d.background.uuidString) == nil && keys.user(of: two) == "Something")
        keys.buildMenu(); #expect(d.b.context.ui.menuItems.filter { $0.menu == "DJ" }.map(\.title) == ["Background", "Entrance", "Next track", "Fade out"]); #expect(keys.user(of: one, except: d.background.uuidString) == nil, "its own menu does not count")
    }
    @Test func savedRulesSurvive() throws {
        var p = MediaPlaylist(name: "x", isAudio: true); p.dj = DJRules(.back); p.dj?.shortcut = KeyShortcut(18, .control); p.dj?.longest = 12
        #expect(try JSONDecoder().decode(MediaPlaylist.self, from: JSONEncoder().encode(p)) == p)
        let later = try JSONDecoder().decode(DJRules.self, from: Data(#"{"ending":"sideways","fade":3,"unknown":1}"#.utf8)); #expect(later.ending == .next && later.fade == 3 && later.volume == 1, "rules from a newer version do not spoil the whole list")
        #expect(try JSONDecoder().decode(MediaPlaylist.self, from: Data(#"{"id":"\#(UUID())","name":"old","items":[],"isAudio":true}"#.utf8)).dj == nil)
    }
}
