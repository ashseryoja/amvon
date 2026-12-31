import Combine
import Core
import Foundation

struct EffectPreset: Codable, Identifiable, Hashable {
    var id = UUID(); var name: String; var effects: MediaEffects
    init(_ name: String, _ change: (inout MediaEffects) -> Void) { self.name = name; effects = MediaEffects(); change(&effects) }
    init(name: String, effects: MediaEffects) { self.name = name; self.effects = effects }
    static let builtIn: [EffectPreset] = [
        .init("Calm behind text") { $0.brightness = -0.22; $0.saturation = 0.85; $0.blur = 0.12 }, .init("Dim") { $0.brightness = -0.35 },
        .init("Warm evening") { $0.tint = .init(0.95, 0.6, 0.3); $0.tintAmount = 0.35; $0.contrast = 1.05 }, .init("Deep sea") { $0.tint = .init(0.1, 0.5, 0.7); $0.tintAmount = 0.6; $0.brightness = -0.1 },
        .init("Black and white") { $0.monochrome = 1; $0.contrast = 1.08 }, .init("Old photo") { $0.sepia = 0.8; $0.vignette = 0.6 }, .init("Soft focus") { $0.blur = 0.35; $0.brightness = 0.05 }, .init("Spotlight") { $0.vignette = 1 },
    ]
}

struct MediaSettings: Codable, Equatable {
    var masterVolume = 1.0, outputDevice: String?, jump = 15.0
    /// Seconds: from one track into the next, at a track's start from silence, and when audio is cleared.
    var crossfade = 2.0, fadeIn = 0.0, fadeOut = 1.5
    var importScaling = MediaScaling.fill, importPlayback = PlaybackMode.loop, importForeground = false, audioPlayback = PlaybackMode.next
    var transition = Core.Transition(.dissolve, duration: 1)
    var thumbnailWidth = 132.0, showsList = false
    /// The column with the playlists is folded away.
    var hidesLists = false
    /// What was open last: the playlist of the media and of the audio, and the folders that are closed.
    var mediaList: UUID?, audioList: UUID?, closedFolders: Set<String> = []
    /// Where the browser looks for words that are no address.
    var webSearch = WebSearch.youtube
    var recording = RecordingSettings()
    /// Keys of the DJ panel that belong to no playlist.
    var djKeys: [String: KeyShortcut] = [DJKeys.Action.next.rawValue: KeyShortcut(45, .control), DJKeys.Action.stop.rawValue: KeyShortcut(29, .control)]
    init() {}
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self), n = MediaSettings()
        func v<T: Decodable>(_ k: CodingKeys, _ or: T) throws -> T { try c.decodeIfPresent(T.self, forKey: k) ?? or }
        masterVolume = try v(.masterVolume, n.masterVolume); outputDevice = try c.decodeIfPresent(String.self, forKey: .outputDevice); jump = try v(.jump, n.jump)
        crossfade = try v(.crossfade, n.crossfade); fadeIn = try v(.fadeIn, n.fadeIn); fadeOut = try v(.fadeOut, n.fadeOut)
        importScaling = try v(.importScaling, n.importScaling); importPlayback = try v(.importPlayback, n.importPlayback)
        importForeground = try v(.importForeground, n.importForeground); audioPlayback = try v(.audioPlayback, n.audioPlayback); transition = try v(.transition, n.transition)
        thumbnailWidth = try v(.thumbnailWidth, n.thumbnailWidth); showsList = try v(.showsList, n.showsList); hidesLists = try v(.hidesLists, n.hidesLists); webSearch = try v(.webSearch, n.webSearch); recording = try v(.recording, n.recording); djKeys = try v(.djKeys, n.djKeys)
        mediaList = try c.decodeIfPresent(UUID.self, forKey: .mediaList); audioList = try c.decodeIfPresent(UUID.self, forKey: .audioList); closedFolders = try v(.closedFolders, n.closedFolders)
    }
}

/// Settings and effect presets of one workspace.
@MainActor final class SettingsBox: ObservableObject {
    @Published var value: MediaSettings { didSet { store.items = [value] } }
    @Published var presets: [EffectPreset] { didSet { presetStore.items = presets } }
    private let store: Store<MediaSettings>, presetStore: Store<EffectPreset>
    private var bag: Set<AnyCancellable> = []
    init(_ w: Workspace) {
        store = w.list("media-settings"); presetStore = w.list("effect-presets")
        value = store.items.first ?? MediaSettings(); presets = presetStore.items
        store.replaced.sink { [weak self] in if let v = self?.store.items.first { self?.value = v } }.store(in: &bag)
        presetStore.replaced.sink { [weak self] in if let self { self.presets = self.presetStore.items } }.store(in: &bag)
    }
}
