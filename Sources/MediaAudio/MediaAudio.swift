import SwiftUI
import Core
import Render
import ProFormat

@MainActor public final class MediaAudioModule: FeatureModule {
    public static let title = "MediaAudio"
    private(set) var engine: MediaEngine?
    private let media = BinModel(), audio = BinModel()
    private(set) var dj: DJModel?
    public init() {}
    public func finish() { engine?.finish() }

    public func activate(_ context: AppContext) {
        let env = ProcessInfo.processInfo
        // Snapshots and checks run beside the user's work: no sound then.
        activate(context, silent: env.environment["AMVON_SILENT"] != nil || env.arguments.contains("--snapshot"))
    }
    func activate(_ context: AppContext, silent: Bool, cacheFolder: URL? = nil) {
        let e = MediaEngine(context, silent: silent, cacheFolder: cacheFolder), ui = context.ui, media = media, audio = audio
        engine = e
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
        ui.addMenu("Media", "Play or pause media", key: "p", modifiers: v) { [weak e] in e?.perform(.toggle, on: .media) }
        ui.addMenu("Media", "Jump back in media", key: left, modifiers: v) { [weak e] in e.map { _ = $0.perform(.skip(-$0.settings.value.jump), on: .media) } }
        ui.addMenu("Media", "Jump forward in media", key: right, modifiers: v) { [weak e] in e.map { _ = $0.perform(.skip($0.settings.value.jump), on: .media) } }
        ui.addMenu("Media", "Last 30 seconds of media", key: "e", modifiers: v) { [weak e] in e?.jumpToLast(30, on: .media) }
        ui.addMenu("Media", "Next marker in media", key: "m", modifiers: v) { [weak e] in e?.jumpToNextMarker(on: .media) }
        ui.addMenu("Media", "Go back to the media before", key: "b", modifiers: v) { [weak e] in guard let e else { return }; if e.announcements.back != nil { e.goBack(on: .announcements) } else if e.video.back != nil { e.goBack(on: .media) } }
        ui.addMenu("Media", "Show the web page on screen or take it off", key: "b", modifiers: [.command, .control]) { [weak e] in e?.browser.toggle() }
        ui.addMenu("Media", "Play or pause the web video", modifiers: []) { [weak e] in e?.perform(.toggle, on: .videoInput) }
        ui.addMenu("Media", "Play or pause audio", key: "p", modifiers: a) { [weak e] in e?.perform(.toggle, on: .audio) }
        ui.addMenu("Media", "Previous track", key: left, modifiers: a) { [weak e] in e?.step(-1, on: .audio) }
        ui.addMenu("Media", "Next track", key: right, modifiers: a) { [weak e] in e?.step(1, on: .audio) }
        ui.addMenu("Media", "Last 30 seconds of audio", key: "e", modifiers: a) { [weak e] in e?.jumpToLast(30, on: .audio) }
        ui.addMenu("Media", "Next marker in audio", key: "m", modifiers: a) { [weak e] in e?.jumpToNextMarker(on: .audio) }
        ui.addMenu("Media", "Edit selected media…", key: "i", modifiers: v) { [weak e] in if let id = media.anchor ?? audio.anchor { e?.inspect(id) } else { ui.openWindow("media-inspector") } }
        model.keys.start()
        ui.addMenu("Media", "Show or hide the list of playlists", key: "m", modifiers: [.command, .control]) { [weak e] in e?.settings.value.hidesLists.toggle() }
        ui.addMenu("Media", "Find missing files…", modifiers: []) { [weak e] in e?.locateAll() }
        ui.addMenu("Media", "Start or stop recording", key: "r", modifiers: v) { [weak e] in e.map { _ = $0.context.commands.run(.record($0.recorder.phase != .recording)) } }
    }
}
