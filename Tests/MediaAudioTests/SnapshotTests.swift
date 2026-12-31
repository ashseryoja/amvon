import Testing
import SwiftUI
import Core
import Render
@testable import MediaAudio

/// Pictures of every view for looking at, not for comparing: AMVON_SHOTS=<folder> scripts/sw test --filter SnapshotTests
@Suite(.enabled(if: ProcessInfo.processInfo.environment["AMVON_SHOTS"] != nil)) @MainActor struct SnapshotTests {
    let folder = URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_SHOTS"] ?? "/tmp")
    private func shoot<V: View>(_ name: String, _ w: Double, _ h: Double, wait: Double = 0.6, _ v: V) async {
        let root = v.frame(width: w, height: h).dsPanel().padding(8).background(Ground()).tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
        let win = NSWindow(contentRect: CGRect(x: -9000, y: -9000, width: w + 16, height: h + 16), styleMask: [.borderless], backing: .buffered, defer: false)
        win.isReleasedWhenClosed = false; win.appearance = NSAppearance(named: .darkAqua)
        let host = NSHostingView(rootView: root); win.contentView = host; win.orderBack(nil)
        await pause(wait); host.layoutSubtreeIfNeeded()
        if let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds) { host.cacheDisplay(in: host.bounds, to: rep); try? rep.representation(using: .png, properties: [:])?.write(to: folder.appendingPathComponent(name + ".png")) }
        win.close()
    }
    private func filled() async throws -> (Bench, [MediaItem], [MediaItem]) {
        let b = Bench(); var video: [MediaItem] = [], audio: [MediaItem] = []
        let tones: [(String, Make.Look, Make.Look)] = [("Sunrise loop", .init(r: 0.9, g: 0.45, b: 0.2), .init(r: 0.35, g: 0.1, b: 0.3)), ("Deep water", .init(r: 0.05, g: 0.35, b: 0.5), .init(r: 0.02, g: 0.12, b: 0.25)), ("Welcome film", .init(r: 0.75, g: 0.75, b: 0.8), .init(r: 0.2, g: 0.2, b: 0.25))]
        for (n, a, c) in tones { let u = b.file("\(n).mov"); try await Make.clip(u, seconds: 8, rate: 10, left: c) { _ in a }; video.append(b.item(u)) }
        for (n, c) in [("Paper texture", Make.Look(r: 0.85, g: 0.8, b: 0.7)), ("Forest", .init(r: 0.12, g: 0.35, b: 0.2))] { Make.picture(b.file("\(n).png"), c, size: CGSize(width: 1920, height: 1080)); video.append(b.item(b.file("\(n).png"), .image)) }
        video[2].isForeground = true; video[2].playback = .stop; video[2].settings.markers = [MediaMarker(time: 2, name: "Lights down", command: .clear(.slide)), MediaMarker(time: 6, name: "Band starts", command: .nextSlide)]; video[2].inPoint = 0.5; video[2].outPoint = 7.4
        video.append(b.item(b.file("Old countdown.mov"))); video[1].settings.effects.brightness = -0.2; video[1].settings.effects.tintAmount = 0.4
        for (i, n) in ["Before the service", "Offering, piano", "Closing song, long name that does not fit in one line"].enumerated() { try Make.tone(b.file("\(n).wav"), seconds: 20 + Double(i) * 7, level: 0.1); audio.append(b.item(b.file("\(n).wav"), .audio) { $0.playback = i == 1 ? .loop : .next }) }
        let id = b.library.addPlaylist("Backgrounds", audio: false); b.library.change(playlist: id) { $0.items = video }
        for n in ["Films", "Countdowns"] { let p = b.library.addPlaylist(n, audio: false, folder: "Events"); b.library.change(playlist: p) { $0.items = [] } }
        let m = b.library.addPlaylist("Sunday", audio: true); b.library.change(playlist: m) { $0.items = audio; $0.shuffles = true }
        return (b, video, audio)
    }
    @Test func empty() async {
        let b = Bench(), m = BinModel()
        await shoot("bin-empty", 1000, 216, MediaBin(b.engine, m)); await shoot("audio-empty", 328, 420, AudioBin(b.engine, m)); await shoot("transport-idle", 328, 44, TransportPanel(b.engine)); await shoot("inspector-empty", 960, 600, MediaInspector(b.engine))
        m.open(MediaPlaylist.inputsID); await shoot("inputs-empty", 1000, 216, MediaBin(b.engine, m))
    }
    @Test func filledBins() async throws {
        let (b, v, a) = try await filled(), m = BinModel(), s = BinModel(); m.open(b.library.all[0].id)
        b.engine.play(v[2]); b.engine.play(a[0]); b.engine.queue([a[2].id]); #expect(await soon { b.engine.picture?.phase == .playing && b.engine.sound?.phase == .playing }); await pause(1.2)
        m.selection = [v[1].id]
        await shoot("bin", 1000, 216, wait: 1.2, MediaBin(b.engine, m)); for w in [280, 420, 540, 700] { await shoot("bin-\(w)", Double(w), 216, MediaBin(b.engine, m)) }
        b.engine.settings.value.hidesLists = true; await shoot("bin-folded", 300, 216, MediaBin(b.engine, m)); m.search = "Forest"; await shoot("bin-search", 300, 216, MediaBin(b.engine, m)); m.search = ""; b.engine.settings.value.hidesLists = false
        b.engine.settings.value.outputDevice = "gone"; await shoot("audio-output", 280, 360, AudioBin(b.engine, s)); s.search = "song"; await shoot("audio-search", 328, 420, AudioBin(b.engine, s)); s.search = ""; b.engine.settings.value.outputDevice = nil
        await shoot("audio", 328, 420, AudioBin(b.engine, s)); await shoot("transport", 328, 250, TransportPanel(b.engine)); await shoot("transport-narrow", 280, 250, TransportPanel(b.engine)); await shoot("audio-narrow", 280, 360, AudioBin(b.engine, s))
        b.engine.settings.value.showsList = true; b.engine.play(v[5]); await shoot("bin-list", 1000, 320, MediaBin(b.engine, m)); b.engine.settings.value.showsList = false; b.context.ui.notices.current = nil
        b.engine.settings.value.recording.folder = b.file("out").path; b.context.commands.run(.record(true)); await pause(2.2); print("dropped before the snapshot:", b.engine.recorder.dropped); await shoot("transport-recording", 328, 250, TransportPanel(b.engine)); b.context.commands.run(.record(false)); _ = await soon { b.engine.recorder.phase == .idle }
        await shoot("bin-notice", 1000, 260, MediaBin(b.engine, m))
        m.open(MediaPlaylist.inputsID); let id = b.library.addInput("Test pattern", device: InputSession.patternID); b.library.addInput("Balcony camera", device: "gone"); b.context.commands.run(.videoInput(id)); await shoot("inputs", 1000, 216, wait: 1, MediaBin(b.engine, m))
        b.engine.inspected = id; await shoot("inspector-input", 960, 620, wait: 1, MediaInspector(b.engine))
    }
    @Test func returning() async throws {
        let (b, v, a) = try await filled(); b.library.change([v[2].id]) { MediaEnd.clear.apply(to: &$0) }; b.engine.play(v[0]); b.engine.play(a[0]); #expect(await soon { b.engine.picture?.phase == .playing }); b.engine.play(b.library.item(v[2].id)!); #expect(await soon { b.engine.picture?.phase == .playing }); await pause(1)
        await shoot("transport-back", 328, 250, TransportPanel(b.engine)); await shoot("transport-back-narrow", 280, 250, TransportPanel(b.engine))
    }
    @Test func dj() async throws {
        let e = Bench(), m0 = e.module.dj!; await shoot("dj-empty", 328, 420, DJPanel(m0)); await shoot("dj-new", 340, 330, NewDJPlaylist(model: m0) {})
        let (b, _, audio) = try await filled(), m = b.module.dj!, back = m.add("Background", .next), one = m.add("Walking on stage", .back), pause = m.add("Breaks, loud and long name of a list", .next); m.add("Stings", .stop)
        func copies(_ n: Int) -> [MediaItem] { (0..<n).map { k in var i = audio[k % 3]; i.id = UUID(); return i } }
        b.library.change(playlist: back) { $0.items = copies(3) }; b.library.change(playlist: one) { $0.items = copies(12); $0.dj?.longest = 15 }; b.library.change(playlist: pause) { $0.items = copies(2) + [b.item(b.file("lost.wav"), .audio)]; $0.shuffles = nil }
        b.engine.dj.press(back); #expect(await soon { b.engine.sound?.phase == .playing }); await MediaAudioTests.pause(2.2); await shoot("dj-background", 328, 420, DJPanel(m)); b.engine.dj.press(one); await MediaAudioTests.pause(2)
        await shoot("dj-entrance", 328, 420, DJPanel(m)); m.show(one); await shoot("dj-tracks", 328, 420, DJPanel(m)); m.showsRules = true; await shoot("dj-rules-back", 328, 640, DJPanel(m)); m.show(back); m.showsRules = true; await shoot("dj-rules-next", 328, 700, DJPanel(m))
        await shoot("dj-shortcuts", 340, 330, DJShortcuts(model: m, settings: b.engine.settings, store: b.context.workspace.media)); m.show(m.add("New one", .back)); await shoot("dj-new-page", 328, 420, DJPanel(m))
    }
    /// A workspace of made-up files, to open in the app itself: AMVON_WORKSPACE=<folder>/files/workspace
    @Test func workspace() async throws {
        let (b, _, _) = try await filled(), to = folder.appendingPathComponent("files")
        try? FileManager.default.removeItem(at: to); try FileManager.default.copyItem(at: b.root, to: to)
        let w = Workspace(root: to.appendingPathComponent("workspace")); var all = b.library.all
        for p in all.indices { for i in all[p].items.indices { all[p].items[i].path = all[p].items[i].path.replacingOccurrences(of: b.root.path, with: to.path) } }
        w.media.items = all; w.media.save()
    }
    @Test func inspector() async throws {
        let (b, v, a) = try await filled()
        for (n, i) in [("video", v[2]), ("loop", v[1]), ("image", v[3]), ("audio", a[1]), ("missing", v[5])] { b.engine.inspected = i.id; await shoot("inspector-\(n)", 960, 620, wait: 1.4, MediaInspector(b.engine)) }
    }
    @Test func settings() async {
        let b = Bench(); b.engine.settings.value.recording.megabits = 12
        await shoot("settings-audio", 620, 460, AudioSettings(b.engine).padding(24).toggleStyle(.ds)); await shoot("settings-recording", 620, 640, RecordingSettingsPage(b.engine).padding(24).toggleStyle(.ds)); await shoot("settings-media", 620, 260, MediaSettingsPage(b.context.workspace, b.engine.settings).padding(24).toggleStyle(.ds))
    }
}
