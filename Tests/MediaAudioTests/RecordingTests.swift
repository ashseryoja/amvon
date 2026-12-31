import Testing
import AVFoundation
import Core
@testable import MediaAudio

@Suite(.serialized) @MainActor struct RecordingTests {
    private func bench(_ change: (inout RecordingSettings) -> Void = { _ in }) -> Bench {
        let b = Bench(); b.context.workspace.screens.items[0].size = .init(640, 360)
        b.engine.settings.value.recording.folder = b.file("out").path; change(&b.engine.settings.value.recording); return b
    }
    /// Flash and beep together once a second, so both can be found again in the recording.
    private func flashes(_ b: Bench) async throws -> URL {
        try await b.clip("flash.mov", seconds: 4, picture: { $0.truncatingRemainder(dividingBy: 1) < 0.2 ? .white : .red }, sound: { $0.truncatingRemainder(dividingBy: 1) < 0.2 ? sin($0 * 1000 * 2 * .pi) * 0.6 : 0 })
    }
    @Test func recordsPictureAndSoundInStep() async throws {
        let b = bench(), i = b.item(try await flashes(b)) { $0.scaling = .stretch; $0.playback = .stop }; b.bin([i])
        b.live.mediaTransition = .init(.cut, duration: 0); b.engine.play(i)
        #expect(await soon { b.engine.picture?.phase == .playing })
        b.context.commands.run(.record(true)); #expect(b.live.isRecording && b.engine.recorder.phase == .recording)
        await pause(2.6); #expect(b.engine.recorder.elapsed > 2 && b.engine.recorder.freeBytes != nil); let dropped = b.engine.recorder.dropped; print("dropped while recording:", dropped)
        b.context.commands.run(.record(false)); #expect(await soon { b.engine.recorder.phase == .idle }); #expect(!b.live.isRecording && b.context.ui.notices.current?.text.contains("saved") == true)
        let u = try #require(b.engine.recorder.file), r = try await readBack(u), seconds = try await AVURLAsset(url: u).load(.duration).seconds
        #expect(r.size == CGSize(width: 640, height: 360) && u.pathExtension == "mov")
        #expect(abs(seconds - 2.6) < 0.35, "length \(seconds)"); #expect(Double(r.frames.count + dropped) > seconds * 30 * 0.9, "\(r.frames.count) frames, \(dropped) dropped")
        #expect(zip(r.frames, r.frames.dropFirst()).allSatisfy { $0.time < $1.time })
        #expect(r.frames.contains { $0.colour.r > 0.85 && $0.colour.g < 0.15 && $0.colour.b < 0.15 }, "the red of the clip")
        // Where white begins, a beep must begin.
        let starts = zip(r.frames, r.frames.dropFirst()).filter { $0.colour.g < 0.5 && $1.colour.g > 0.5 }.map(\.1.time)
        let level = stride(from: 0, to: r.sound.count - 240, by: 240).map { (Double($0) / 48000, loudness(r.sound[$0..<$0 + 240])) }
        let beeps = zip(level, level.dropFirst()).filter { $0.1 < 0.1 && $1.1 > 0.1 }.map(\.1.0)
        #expect(starts.count >= 2, "\(starts)"); for s in starts where s > 0.3 { let off = beeps.map { abs($0 - s) }.min() ?? 9; #expect(off < 0.07, "beep and flash are \(off) s apart; flashes \(starts), beeps \(beeps)") }
    }
    @Test func coloursSurvive() async throws {
        let b = bench { $0.includesAudio = false; $0.codec = .hevc; $0.container = .mp4 }; Make.picture(b.file("g.png"), .grey, size: CGSize(width: 640, height: 360))
        b.live.mediaTransition = .init(.cut, duration: 0); b.engine.play(b.item(b.file("g.png"), .image)); #expect(await soon { b.engine.picture?.feed.shown != nil })
        b.context.commands.run(.record(true)); await pause(1); b.context.commands.run(.record(false)); #expect(await soon { b.engine.recorder.phase == .idle })
        let u = try #require(b.engine.recorder.file), asset = AVURLAsset(url: u); #expect(u.pathExtension == "mp4"); #expect(try await asset.loadTracks(withMediaType: .audio).isEmpty)
        let c = colour(try await AVAssetImageGenerator(asset: asset).image(at: CMTime(0.5)).image)
        #expect(abs(c.r - 0.5) < 0.03 && abs(c.g - 0.5) < 0.03 && abs(c.b - 0.5) < 0.03, "middle grey comes back as \(c)")
    }
    @Test func refusesWithoutScreenAndNamesFilesApart() async {
        let b = bench(); b.context.workspace.screens.items.removeAll { !$0.isStage }; b.context.commands.run(.record(true))
        #expect(!b.live.isRecording && b.context.ui.notices.current?.isError == true)
        let now = Date(), one = Recorder.newFile(in: b.root, "mov", now: now); FileManager.default.createFile(atPath: one.path, contents: nil); #expect(Recorder.newFile(in: b.root, "mov", now: now) != one)
    }
}
