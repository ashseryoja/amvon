import Testing
import AVFoundation
import Core
import Render
import ProFormat
@testable import MediaAudio

/// Real players with silent output. Times are generous: other work may run on this Mac at the same moment.
@Suite @MainActor struct PlaybackTests {
    @Test func stopHoldsTheLastPicture() async throws {
        let b = Bench(), u = try await b.clip(seconds: 0.8) { $0 < 0.4 ? .red : .blue }
        let i = b.item(u) { $0.playback = .stop }; b.bin([i]); b.engine.play(i)
        #expect(await soon { b.engine.picture?.phase == .playing && b.engine.picture?.feed.shown != nil })
        #expect(await soon { (colour(b.engine.picture?.feed.shown)?.r ?? 0) > 0.8 })
        #expect(await soon { b.engine.picture?.phase == .ended })
        #expect((colour(b.engine.picture?.feed.shown)?.b ?? 0) > 0.8 && b.live.media != nil, "the end stays on screen")
        #expect(b.live.videoRemaining == 0 && b.context.playback?.playback(.media)?.isPlaying == false)
        b.context.playback?.perform(.play, on: .media)
        #expect(await soon { b.engine.picture?.phase == .playing && (b.engine.picture?.position ?? 1) < 0.4 }, "play starts it over")
    }
    @Test func stopCanClearTheScreen() async throws {
        let b = Bench(), u = try await b.clip(seconds: 0.4), i = b.item(u) { $0.playback = .stop; $0.settings.clearsAtEnd = true }
        b.bin([i]); b.engine.play(i)
        #expect(await soon { b.live.media == nil })
    }
    @Test func loopRunsWithoutAGap() async throws {
        let b = Bench(), u = try await b.clip(seconds: 0.6, picture: { $0 < 0.3 ? .red : .blue }, sound: { sin($0 * 440 * 2 * .pi) * 0.5 })
        let i = b.item(u); b.bin([i])
        b.engine.play(i)
        #expect(await soon { b.engine.picture?.phase == .playing })
        await pause(0.7) // the second player is ready now
        b.engine.bus.begin(at: hostNow())
        await pause(2.6)
        let s = b.engine.bus.read(upTo: Int(2.2 * AudioBus.rate)).samples, mono = stride(from: 0, to: s.count, by: 2).map { s[$0] }
        // 20 ms pieces, leaving out the start, where blocks fetched before listening began are missing.
        let quiet = stride(from: 24000, to: mono.count - 960, by: 960).filter { loudness(mono[$0..<$0 + 960]) < 0.15 }
        #expect(quiet.count <= 1, "the tone goes on across four loops; silent pieces at \(quiet.map { Double($0) / 48000 })")
        #expect(b.engine.picture?.phase == .playing && b.live.media != nil)
    }
    @Test func loopCountEnds() async throws {
        let b = Bench(), u = try await b.clip(seconds: 0.5), i = b.item(u) { $0.settings.loopCount = 2 }
        b.bin([i]); b.engine.play(i)
        #expect(await soon { b.engine.picture?.phase == .playing }); let t = hostNow()
        #expect(await soon { b.engine.picture?.phase == .ended })
        #expect(hostNow() - t > 0.85 && hostNow() - t < 1.6, "twice half a second")
    }
    @Test func softLoopBlendsEndIntoStart() async throws {
        let b = Bench(), u = try await b.clip(seconds: 1.6) { $0 < 0.8 ? .red : .blue }
        let i = b.item(u) { $0.settings.softLoop = 0.6 }; b.bin([i]); b.engine.play(i)
        var mixed = false
        #expect(await soon { if let c = colour(b.engine.picture?.feed.shown), c.r > 0.25, c.r < 0.9, c.b > 0.25, c.b < 0.9 { mixed = true }; return mixed }, "a picture between red and blue")
        #expect(await soon { let c = colour(b.engine.picture?.feed.shown); return (c?.r ?? 0) > 0.9 && (c?.b ?? 1) < 0.1 }, "then the start alone")
    }
    @Test func inAndOutPointsLimitPlayback() async throws {
        let b = Bench(), u = try await b.clip(seconds: 2) { $0 < 0.7 ? .red : $0 < 1.3 ? .green : .blue }
        let i = b.item(u) { $0.playback = .stop; $0.inPoint = 0.8; $0.outPoint = 1.2 }; b.bin([i]); b.engine.play(i)
        #expect(await soon { b.engine.picture?.feed.shown != nil })
        #expect((colour(b.engine.picture?.feed.shown)?.g ?? 0) > 0.8, "starts at the in point")
        #expect(await soon { b.engine.picture?.phase == .ended }); #expect((colour(b.engine.picture?.feed.shown)?.g ?? 0) > 0.8, "ends at the out point")
        #expect(abs((b.engine.picture?.position ?? 0) - 1.2) < 0.06)
    }
    @Test func nextPlaysTheFollowingItem() async throws {
        let b = Bench(), a = b.item(try await b.clip("a.mov", seconds: 0.8)) { $0.playback = .next }, c = b.item(try await b.clip("b.mov", seconds: 0.8) { _ in .blue }) { $0.playback = .stop }
        b.bin([a, c]); b.engine.play(a)
        #expect(await soon { b.live.media?.item.id == c.id }); #expect(await soon { b.engine.picture?.phase == .playing && (colour(b.engine.picture?.feed.shown)?.b ?? 0) > 0.8 })
        #expect(await soon { b.engine.picture?.phase == .ended })
    }
    @Test func picturesCanAdvanceToo() async {
        let b = Bench(); Make.picture(b.file("1.png"), .red); Make.picture(b.file("2.png"), .green)
        let one = b.item(b.file("1.png"), .image) { $0.playback = .next; $0.settings.stillDuration = 0.5 }, two = b.item(b.file("2.png"), .image)
        b.bin([one, two]); b.engine.play(one)
        #expect(await soon { (colour(b.engine.picture?.feed.shown)?.r ?? 0) > 0.9 }); #expect(b.context.playback?.playback(.media) == nil, "a still picture has no position")
        #expect(await soon { (colour(b.engine.picture?.feed.shown)?.g ?? 0) > 0.9 }); #expect(b.live.media?.item.id == two.id)
    }
    @Test func tracksCrossfade() async throws {
        let b = Bench(); b.engine.settings.value.crossfade = 0.6
        try Make.tone(b.file("a.wav"), seconds: 2, hertz: 440); try Make.tone(b.file("b.wav"), seconds: 3, hertz: 880)
        let x = b.item(b.file("a.wav"), .audio) { $0.playback = .next }, y = b.item(b.file("b.wav"), .audio) { $0.playback = .stop }
        b.bin([x, y], audio: true); b.engine.play(x)
        #expect(await soon { b.engine.sound?.phase == .playing }); let first = b.engine.sound
        #expect(b.engine.sound?.fadeLevel == 1, "from silence there is no fade in by default")
        #expect(await soon { b.live.audio?.item.id == y.id }, "the next track starts before the end")
        #expect((first?.remaining ?? 0) > 0.2 && first?.phase == .playing, "both are heard together")
        await pause(0.35)
        let down = first?.fadeLevel ?? 1, up = b.engine.sound?.fadeLevel ?? 0
        #expect(down < 0.95 && down > 0.02 && up > 0.05 && up < 0.98, "one goes down (\(down)) while the other comes up (\(up))")
        #expect(await soon { b.engine.sound?.fadeLevel == 1 })
    }
    /// Timelines start their own copy of a track at any moment and take the time from it.
    @Test func timelinesStartAnywhereAndReadFileTime() async throws {
        let b = Bench(), u = b.file("song.wav"); try Make.tone(u, seconds: 5)
        let kept = b.item(u, .audio) { $0.inPoint = 0.4; $0.outPoint = 1; $0.playback = .loop }; b.bin([kept], audio: true)
        var own = b.item(u, .audio) { $0.playback = .stop }; own.inPoint = 2
        b.live.audio = LiveMedia(own); var seen: [Double] = []
        #expect(await soon { if let s = b.context.playback?.playback(.audio) { seen.append(s.position) }; return (seen.last ?? 0) > 2.3 })
        #expect(seen.allSatisfy { $0 >= 1.99 }, "never the start of the file, also while loading: \(seen.min() ?? -1)"); #expect(zip(seen, seen.dropFirst()).allSatisfy { $1 >= $0 - 0.02 }, "and never backwards")
        #expect(abs((b.context.playback?.playback(.audio)?.duration ?? 0) - 5) < 0.05, "the whole file, not the bin's part of it")
        b.library.change([kept.id]) { $0.volume = 0.2 }; #expect(b.live.audio?.item.volume == 1 && b.live.audio?.item.inPoint == 2, "edits in the bin leave it alone")
        b.context.commands.run(.audio(own)); #expect(b.live.audio?.item.inPoint == 0.4, "a command uses the bin's settings")
    }
    @Test func clearingFadesThenReleases() async throws {
        let b = Bench(), u = try await b.clip(seconds: 3), i = b.item(u); b.bin([i]); b.live.mediaTransition = .init(.dissolve, duration: 0.5); b.engine.play(i)
        #expect(await soon { b.engine.picture?.phase == .playing && b.engine.picture?.fadeLevel == 1 })
        weak let p = b.engine.picture
        b.context.commands.run(.clear(.media)); #expect(b.engine.picture == nil && p != nil, "it runs on under the transition")
        await pause(0.2); #expect((p?.fadeLevel ?? 1) < 0.95)
        #expect(await soon(3) { p == nil }, "and is let go afterwards"); #expect(b.live.videoRemaining == nil && b.engine.video.item == nil)
    }
    @Test func remainingTimeCountsDown() async throws {
        let b = Bench(), u = try await b.clip(seconds: 3), i = b.item(u) { $0.playback = .stop }; b.bin([i]); try Make.tone(b.file("t.wav"), seconds: 2.5)
        b.engine.play(i); b.engine.play(b.item(b.file("t.wav"), .audio) { $0.playback = .stop })
        #expect(await soon { b.live.videoRemaining == 3 && b.live.audioRemaining == 3 })
        #expect(await soon { b.live.videoRemaining == 2 && b.live.audioRemaining == 2 }); #expect((1.5...2.1).contains(b.engine.video.remaining ?? 0))
        #expect(await soon { b.live.audioRemaining == nil && b.live.audio == nil }, "a finished track leaves the layer")
        b.library.change([i.id]) { $0.playback = .loop }
        #expect(await soon { b.live.videoRemaining == nil }, "a looping background has no end to count to")
    }
    @Test func transportSeeksPausesAndSkips() async throws {
        let b = Bench(), u = try await b.clip(seconds: 4) { $0 < 2 ? .red : .blue }, i = b.item(u) { $0.playback = .stop }; b.bin([i]); b.engine.play(i)
        let t = b.context.playback!
        #expect(await soon { t.playback(.media)?.isPlaying == true && b.engine.picture?.phase == .playing }); #expect(abs((t.playback(.media)?.duration ?? 0) - 4) < 0.05)
        t.perform(.pause, on: .media); await pause(0.1); let p = t.playback(.media)!.position; await pause(0.3)
        #expect(abs(t.playback(.media)!.position - p) < 0.02 && t.playback(.media)?.isPlaying == false)
        t.perform(.seek(3), on: .media); #expect(await soon { (colour(b.engine.picture?.feed.shown)?.b ?? 0) > 0.8 }, "the picture follows while paused"); #expect(abs(t.playback(.media)!.position - 3) < 0.05)
        t.perform(.skip(-2.5), on: .media); #expect(await soon { (colour(b.engine.picture?.feed.shown)?.r ?? 0) > 0.8 })
        for x in stride(from: 0.2, through: 2.5, by: 0.1) { t.perform(.seek(x), on: .media) } // as when dragging
        #expect(await soon { (colour(b.engine.picture?.feed.shown)?.b ?? 0) > 0.8 }); #expect(abs(t.playback(.media)!.position - 2.5) < 0.05)
        t.perform(.toggle, on: .media); #expect(await soon { (t.playback(.media)?.position ?? 0) > 2.7 })
        #expect(!t.perform(.play, on: .audio) && !t.perform(.seek(.nan), on: .media) && t.playback(.slide) == nil)
        b.engine.jumpToLast(0.5, on: .media); #expect(await soon { b.engine.picture?.phase == .ended })
    }
    @Test func markersRunCommands() async throws {
        let b = Bench(), u = try await b.clip(seconds: 0.9), i = b.item(u) { $0.settings.markers = [MediaMarker(time: 0, name: "start", command: .macro(id: "start", name: "")), MediaMarker(time: 0.5, command: .macro(id: "middle", name: ""))] }
        var said: [String] = []; b.context.workspace.macros.items = ["start", "middle"].map { var m = MacroSpec(name: $0); m.id = $0; return m }; let watch = b.context.commands.performed.sink { if case .macro(let s, _) = $0 { said.append(s) } }; defer { watch.cancel() }
        b.bin([i]); b.engine.play(i)
        #expect(await soon { said.count >= 4 }); #expect(Array(said.prefix(4)) == ["start", "middle", "start", "middle"], "once each time round")
        b.library.change([i.id]) { $0.playback = .stop }; b.engine.play(b.library.item(i.id)!); #expect(await soon { b.engine.picture?.phase == .playing }); b.context.playback?.perform(.pause, on: .media); said = []
        b.context.playback?.perform(.seek(0.8), on: .media); await pause(0.2); #expect(said.isEmpty, "jumping over a marker does not run it")
    }
    @Test func missingFileKeepsWhatIsOnAir() async throws {
        let b = Bench(), u = try await b.clip(seconds: 2), i = b.item(u), gone = b.item(b.file("gone.mov")); b.bin([i, gone]); b.engine.play(i)
        #expect(await soon { b.engine.picture?.phase == .playing })
        b.engine.play(gone)
        #expect(b.live.media?.item.id == i.id && b.context.ui.notices.current?.text.contains("gone") == true && b.context.ui.notices.current?.button != nil)
        b.live.media = LiveMedia(gone) // set directly, past the checks
        #expect(await soon { if case .failed = b.engine.video.phase { return true }; return false }); #expect(b.context.playback?.playback(.media) == nil && !b.context.playback!.perform(.play, on: .media))
    }
    @Test func damagedFileIsReported() async throws {
        let b = Bench(), bad = b.file("bad.mov"), half = b.file("half.mov"), notes = b.file("notes.mp3"); try Data((0..<9000).map { UInt8(truncatingIfNeeded: $0 &* 31) }).write(to: bad); try Data("text".utf8).write(to: notes)
        let good = try await b.clip("whole.mov", seconds: 2); let d = try Data(contentsOf: good); try d.prefix(d.count / 2).write(to: half)
        for (u, k) in [(bad, MediaItem.Kind.video), (half, .video), (bad, .image)] {
            b.context.ui.notices.current = nil; b.engine.play(b.item(u, k)); #expect(await soon { if case .failed = b.engine.video.phase { return true }; return false }, "\(u.lastPathComponent)"); #expect(b.context.ui.notices.current?.isError == true)
        }
        b.engine.play(b.item(notes, .audio)); #expect(await soon { if case .failed = b.engine.audio.phase { return true }; return false })
        b.engine.play(b.item(good)); #expect(await soon { b.engine.picture?.phase == .playing }, "the next good file plays")
    }
    @Test func sameBackgroundKeepsRunningAcrossSlides() async throws {
        let b = Bench(), u = try await b.clip(seconds: 3), i = b.item(u); b.bin([i])
        let slide = MediaItem(name: "clip", path: u.path, kind: .video)
        b.context.commands.run(.media(slide)); #expect(await soon { (b.engine.picture?.position ?? 0) > 0.3 }); let stamp = b.live.media?.stamp
        b.context.commands.run(.media(slide)); #expect(b.live.media?.stamp == stamp, "the next slide of the song does not restart it")
        b.engine.play(i); #expect(b.live.media?.stamp != stamp, "a click in the bin does")
        b.library.change([i.id]) { $0.scaling = .stretch; $0.volume = 0.3 }; #expect(b.live.media?.item.scaling == .stretch && b.engine.picture?.item.volume == 0.3, "edits reach what is on air")
    }
    @Test func foregroundTakesTurnsWithSlides() async throws {
        let b = Bench(); Make.picture(b.file("p.png"), .red); let i = b.item(b.file("p.png"), .image) { $0.isForeground = true }; b.bin([i])
        let doc = try b.context.documents.create(named: "Song", in: b.context.workspace.libraries[0]), cue = doc.content.cues[0].id
        #expect(b.context.commands.show(cue: cue, in: doc)); b.engine.play(i); #expect(b.live.slide == nil && b.live.media != nil)
        #expect(b.context.commands.show(cue: cue, in: doc)); #expect(b.live.slide != nil && b.live.media == nil)
        b.engine.play({ var x = i; x.isForeground = false; return x }()); #expect(b.context.commands.show(cue: cue, in: doc)); #expect(b.live.media != nil, "behind the words it stays")
    }
    @Test func outputsShareOnePicture() async throws {
        let b = Bench(), u = try await b.clip(seconds: 1), i = b.item(u); b.engine.play(i)
        #expect(await soon { b.engine.picture?.feed.shown != nil })
        let m = b.live.media!, one = b.engine.makeLayer(for: m) as? MediaLayer, two = b.engine.makeLayer(for: m) as? MediaLayer
        one?.frame = CGRect(x: 0, y: 0, width: 300, height: 200); two?.frame = CGRect(x: 0, y: 0, width: 90, height: 40)
        for _ in 0..<5 { await pause(0.05); #expect(one?.sublayers?.last?.contents as AnyObject? === two?.sublayers?.last?.contents as AnyObject?) }
        #expect(b.engine.makeLayer(for: LiveMedia(i)) == nil, "only for what is on air")
    }
    @Test func effectsChangeThePicture() async {
        let b = Bench(); Make.picture(b.file("p.png"), .init(r: 0.8, g: 0.2, b: 0.2)); let i = b.item(b.file("p.png"), .image); b.bin([i]); b.engine.play(i)
        #expect(await soon { b.engine.picture?.feed.shown != nil }); let before = colour(b.engine.picture?.feed.shown)!; #expect(abs(before.r - 0.8) < 0.02)
        b.library.change([i.id]) { $0.settings.effects.monochrome = 1 }; #expect(await soon { let c = colour(b.engine.picture?.feed.shown)!; return abs(c.r - c.g) < 0.02 && abs(c.g - c.b) < 0.02 && c.r > 0.1 })
        b.library.change([i.id]) { $0.settings.effects = MediaEffects(); $0.settings.effects.brightness = -0.5 }; #expect(await soon { let c = colour(b.engine.picture?.feed.shown)!; return c.r < before.r - 0.15 && c.r > c.g })
        b.library.change([i.id]) { $0.settings.effects = MediaEffects() }; #expect(await soon { abs(colour(b.engine.picture?.feed.shown)!.r - before.r) < 0.02 }, "back to the original")
        b.library.change([i.id]) { $0.scaling = .fitWithBlur; $0.settings.flipHorizontal = true }; #expect(await soon { b.engine.picture?.feed.shown?.backdrop != nil && b.engine.picture?.feed.shown?.flipX == true })
        for p in EffectPreset.builtIn { #expect(!p.effects.isNeutral, "\(p.name)") }
    }
    @Test func turnedRecordingsStandUpright() async throws {
        let b = Bench(), u = b.file("t.mov"); try await Make.clip(u, seconds: 1, turned: true, left: .blue) { _ in .green }; b.engine.play(b.item(u))
        #expect(await soon { b.engine.picture?.feed.shown?.contents != nil }); let s = b.engine.picture!.feed.shown!.contents as! IOSurfaceRef
        #expect(IOSurfaceGetWidth(s) == 180 && IOSurfaceGetHeight(s) == 320, "\(IOSurfaceGetWidth(s)) × \(IOSurfaceGetHeight(s))")
        let shown = b.engine.picture?.feed.shown; #expect((colour(shown, y: 0.1)?.b ?? 0) > 0.8 && (colour(shown, y: 0.9)?.g ?? 0) > 0.8, "what was left is on top now")
    }
    @Test func inputsShowAndStop() async {
        let b = Bench(), id = b.library.addInput("Test pattern", device: InputSession.patternID); #expect(b.library.addInput("Again", device: InputSession.patternID) == id)
        b.context.commands.run(.media(b.library.item(id)!)); #expect(b.live.videoInput == id && b.live.media == nil, "an input has its own layer")
        let l = b.engine.makeLayer(forInput: id) as? MediaLayer; #expect(await soon { l?.isEmpty == false })
        #expect((colour(b.engine.session(id)?.feed.shown, x: 0.02, y: 0.3)?.r ?? 0) > 0.6)
        weak let s = b.engine.session(id); b.context.commands.run(.clear(.videoInput)); #expect(await soon(3) { s == nil && b.engine.session(id) == nil }, "the device is switched off after the transition")
        let lost = b.library.addInput("Old camera", device: "no-such-device"); b.context.commands.run(.videoInput(lost))
        #expect(await soon { b.context.ui.notices.current?.text.contains("not connected") == true && b.live.videoInput == nil })
        b.context.commands.run(.videoInput(UUID())); #expect(b.live.videoInput == nil)
    }
}
