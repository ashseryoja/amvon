import SwiftUI
import Core
import Render
import ProFormat

@MainActor public final class MediaAudioModule: FeatureModule {
    public static let title = "MediaAudio"
    private(set) var engine: MediaEngine?
    private(set) var media = BinModel(), audio = BinModel()
    private(set) var dj: DJModel?
    public init() {}
    public func finish() { engine?.finish() }

    public func activate(_ context: AppContext) {
        let env = ProcessInfo.processInfo
        // Snapshots and checks run beside the user's work: no sound then.
        activate(context, silent: env.environment["AMVON_SILENT"] != nil || env.arguments.contains("--snapshot"))
        if !env.arguments.contains("--snapshot"), !env.arguments.contains("--bench") { context.ui.keepTool() }
    }
    func activate(_ context: AppContext, silent: Bool, cacheFolder: URL? = nil) {
        let e = MediaEngine(context, silent: silent, cacheFolder: cacheFolder), ui = context.ui, s = e.settings
        engine = e
        let media = BinModel(s.value.mediaList) { s.value.mediaList = $0 }, audio = BinModel(s.value.audioList) { s.value.audioList = $0 }
        self.media = media; self.audio = audio
        context.mediaSurfaces = e; context.playback = e; context.sound = e.liveSound
        ui.add(.bottom, id: "media", title: "Media", symbol: "photo.on.rectangle", order: 10) { MediaBin(e, media) }
        ui.add(.transport, id: "transport", title: "Playback", symbol: "play", order: 10) { TransportPanel(e) }
        ui.add(.menuBar, id: "playing", title: "Playback", symbol: "play", order: 20) { NowPlaying(e) }
        ui.add(.tool, id: "audio", title: "Audio", symbol: "music.note", order: 10) { AudioBin(e, audio) }
        let model = DJModel(e); dj = model
        ui.add(.tool, id: "dj", title: "DJ", symbol: "headphones", order: 15) { DJPanel(model) }
        // The order keeps it out of the choice of modes: it has a button of its own in the middle.
        ui.add(.mode, id: "browser", title: "Browser", symbol: "globe", order: 100) { BrowserView(e) }
        ui.add(.center, id: "browser", title: "Browser", symbol: "globe", order: 10) { BrowserButton(ui: ui, browser: e.browser) }
        ui.add(.window, id: "media-inspector", title: "Media inspector", symbol: "slider.horizontal.below.rectangle", order: 60) { MediaInspector(e) }
        ui.add(.settings, id: "audio", title: "Audio", symbol: "speaker.wave.2", order: 30) { AudioSettings(e) }
        ui.add(.settings, id: "media", title: "Media", symbol: "photo.on.rectangle", order: 31) { MediaSettingsPage(context.workspace, e.settings) }
        ui.add(.settings, id: "recording", title: "Recording", symbol: "record.circle", order: 32) { RecordingSettingsPage(e) }

        let left = String(UnicodeScalar(NSLeftArrowFunctionKey)!), right = String(UnicodeScalar(NSRightArrowFunctionKey)!), v: NSEvent.ModifierFlags = [.command, .option], a: NSEvent.ModifierFlags = [.command, .option, .shift]
        // What stands in the menu says what it would do now, and is grey when that is nothing.
        func item(_ title: String, _ key: String = "", _ m: NSEvent.ModifierFlags = [], when: (@MainActor (MediaEngine) -> Bool)? = nil, now: (@MainActor (MediaEngine) -> String)? = nil, _ run: @escaping @MainActor (MediaEngine) -> Void) {
            ui.addMenu("Media", title, key: key, modifiers: m, titleNow: now.map { f in { [weak e] in e.map(f) ?? title } }, isEnabled: when.map { f in { [weak e] in e.map(f) ?? false } }) { [weak e] in e.map(run) }
        }
        let film: @MainActor (MediaEngine) -> Bool = { $0.video.duration != nil }, sound: @MainActor (MediaEngine) -> Bool = { $0.audio.item != nil }
        item("Play or pause media", "p", v, when: film, now: { $0.video.isPlaying ? "Pause media" : "Play media" }) { $0.perform(.toggle, on: .media) }
        item("Jump back in media", left, v, when: film) { $0.perform(.skip(-$0.settings.value.jump), on: .media) }
        item("Jump forward in media", right, v, when: film) { $0.perform(.skip($0.settings.value.jump), on: .media) }
        item("Last 30 seconds of media", "e", v, when: film) { $0.jumpToLast(30, on: .media) }
        item("Next marker in media", "m", v, when: { $0.video.nextMarker != nil }) { $0.jumpToNextMarker(on: .media) }
        item("Go back to the media before", "b", v, when: { $0.announcements.back != nil || $0.video.back != nil }) { e in e.goBack(on: e.announcements.back != nil ? .announcements : .media) }
        item("Show the web page on screen or take it off", "b", [.command, .control], now: { $0.web.item == nil ? "Show the web page on screen" : "Take the web page off the screen" }) { $0.browser.toggle() }
        item("Play or pause the web video", when: { $0.web.item != nil }, now: { $0.web.isPlaying ? "Pause the web video" : "Play the web video" }) { $0.perform(.toggle, on: .videoInput) }
        item("Play or pause audio", "p", a, when: sound, now: { $0.audio.isPlaying ? "Pause audio" : "Play audio" }) { $0.perform(.toggle, on: .audio) }
        item("Previous track", left, a, when: sound) { $0.step(-1, on: .audio) }
        item("Next track", right, a, when: sound) { $0.step(1, on: .audio) }
        item("Last 30 seconds of audio", "e", a, when: sound) { $0.jumpToLast(30, on: .audio) }
        item("Next marker in audio", "m", a, when: { $0.audio.nextMarker != nil }) { $0.jumpToNextMarker(on: .audio) }
        item("Edit selected media…", "i", v, when: { [weak self] e in self?.chosen != nil || e.inspected != nil }) { [weak self] e in if let id = self?.chosen { e.inspect(id) } else { ui.openWindow("media-inspector") } }
        model.keys.start()
        item("Show or hide the list of playlists", "m", [.command, .control], now: { $0.settings.value.hidesLists ? "Show the list of playlists" : "Hide the list of playlists" }) { $0.settings.value.hidesLists.toggle() }
        item("Find missing files…", when: { !$0.library.missing().isEmpty }) { $0.locateAll() }
        item("Start or stop recording", "r", v, when: { $0.recorder.phase != .finishing }, now: { $0.recorder.phase == .recording ? "Stop recording" : "Start recording" }) { e in e.context.commands.run(.record(e.recorder.phase != .recording)) }
    }
    /// The item chosen last, in whichever of the three lists that was.
    var chosen: UUID? {
        [media, audio, dj?.bin].compactMap { $0 }.sorted { $0.usedAt > $1.usedAt }.lazy.compactMap { m in m.head.flatMap { id in m.selection.contains(id) ? self.engine?.library.item(id)?.id : nil } }.first
    }
}
