import Foundation
import ProFormat

/// Output layers, top to bottom.
public enum OutputLayer: String, Codable, CaseIterable, Sendable {
    /// Timers took the place messages had, so looks and clear actions made for messages apply to them.
    case mask, timers = "messages", props, announcements, slide, media, videoInput, audio
}

public enum MediaScaling: String, Codable, CaseIterable, Sendable { case fit, fill, stretch, fitWithBlur }
public enum PlaybackMode: String, Codable, CaseIterable, Sendable { case stop, loop, next }

public struct Transition: Codable, Hashable, Sendable {
    public enum Kind: String, Codable, CaseIterable, Sendable { case cut, dissolve, fadeThroughBlack, slideLeft, slideRight, slideUp, slideDown, zoom, wipe }
    public var kind: Kind; public var duration: Double
    public init(_ kind: Kind = .dissolve, duration: Double = 0.3) { self.kind = kind; self.duration = duration }
}

public struct Library: Identifiable, Hashable, Sendable { public var name: String; public var url: URL; public var isExternal: Bool; public var id: URL { url }
    public init(name: String, url: URL, isExternal: Bool = false) { self.name = name; self.url = url; self.isExternal = isExternal } }

public struct PlaylistItem: Codable, Identifiable, Hashable, Sendable {
    public enum Content: Codable, Hashable, Sendable { case header(ProColor), presentation(path: String, arrangement: String?), media(path: String), placeholder }
    public var id = UUID(); public var name: String; public var content: Content
    public init(name: String, content: Content) { self.name = name; self.content = content }
}
public struct Playlist: Codable, Identifiable, Hashable, Sendable {
    public var id = UUID(); public var name: String; public var items: [PlaylistItem] = []; public var folder: String?
    public init(name: String) { self.name = name }
}
public struct MediaItem: Codable, Identifiable, Hashable, Sendable {
    public enum Kind: String, Codable, Sendable { case image, video, audio, input }
    public var id = UUID(); public var name: String; public var path: String; public var kind: Kind
    public var scaling: MediaScaling = .fill; public var playback: PlaybackMode = .loop
    public var inPoint: Double = 0; public var outPoint: Double?; public var volume: Double = 1; public var isForeground = false; public var markers: [Double] = []
    public var options: MediaOptions?
    public init(name: String, path: String, kind: Kind) { self.name = name; self.path = path; self.kind = kind }
}
public struct MediaPlaylist: Codable, Identifiable, Hashable, Sendable {
    public var id = UUID(); public var name: String; public var items: [MediaItem] = []; public var isAudio: Bool
    public var folder: String?; public var shuffles: Bool?; public var repeats: Bool?
    /// Set for playlists of the DJ panel. They are not listed among the audio playlists.
    public var dj: DJRules?
    public init(name: String, isAudio: Bool = false) { self.name = name; self.isAudio = isAudio }
}
/// How a DJ playlist plays: one set of rules for all its tracks.
public struct DJRules: Codable, Hashable, Sendable {
    /// When a track ends: the next one follows, what played before goes on, or it is quiet.
    public enum Ending: String, Codable, CaseIterable, Sendable { case next, back, stop }
    /// The shortcut pressed while the playlist plays: put an end to it, or play another track.
    public enum Again: String, Codable, CaseIterable, Sendable { case end, another }
    public var ending = Ending.next, again = Again.end
    /// Seconds: when this playlist takes over or gives way, and from one of its tracks into the next.
    public var fade = 1.0, crossfade = 2.0
    public var volume = 1.0
    /// Plays no more than this many seconds of each track.
    public var longest: Double?
    /// Goes on from where the playlist was left, not with a new track.
    public var resumes = false
    public var shortcut: KeyShortcut?
    public init(_ ending: Ending = .next) { self.ending = ending }
    public init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self), n = DJRules()
        ending = (try? c.decodeIfPresent(Ending.self, forKey: .ending)) ?? n.ending; again = (try? c.decodeIfPresent(Again.self, forKey: .again)) ?? n.again
        fade = try c.decodeIfPresent(Double.self, forKey: .fade) ?? n.fade; crossfade = try c.decodeIfPresent(Double.self, forKey: .crossfade) ?? n.crossfade
        volume = try c.decodeIfPresent(Double.self, forKey: .volume) ?? n.volume; longest = try c.decodeIfPresent(Double.self, forKey: .longest)
        resumes = try c.decodeIfPresent(Bool.self, forKey: .resumes) ?? n.resumes; shortcut = try? c.decodeIfPresent(KeyShortcut.self, forKey: .shortcut)
    }
}

public struct TimerSpec: Codable, Identifiable, Hashable, Sendable {
    public enum Kind: Codable, Hashable, Sendable { case countdown(seconds: Double), until(secondsFromMidnight: Double), elapsed(from: Double, to: Double?) }
    public var id = UUID(); public var name: String; public var kind: Kind; public var allowsOverrun = false
    public init(name: String, kind: Kind) { self.name = name; self.kind = kind }
}
public extension TimerSpec.Kind {
    /// The settings of a timer as `.pro` files and ProPresenter's own list store them.
    init?(proConfiguration c: WireMessage?) {
        guard let c else { return nil }
        if let m = c.message(1) { self = .countdown(seconds: m.double(1) ?? 0) }
        else if let m = c.message(2) { // seconds, with AM = 0, PM = 1, 24-hour = 2
            let t = m.double(1) ?? 0
            switch m.int(2) ?? 0 { case 0: self = .until(secondsFromMidnight: t.truncatingRemainder(dividingBy: 43_200)); case 1: self = .until(secondsFromMidnight: t.truncatingRemainder(dividingBy: 43_200) + 43_200); default: self = .until(secondsFromMidnight: t) }
        } else if let m = c.message(3) { self = .elapsed(from: m.double(1) ?? 0, to: m.bool(3) ? m.double(2) ?? 0 : nil) }
        else { return nil }
    }
}
public struct PropSpec: Codable, Identifiable, Hashable, Sendable {
    /// `slide` holds an encoded ProSlide, so props use the same editor and renderer as slides.
    public var id = UUID(); public var name: String; public var slide: Data; public var collection = "Default"; public var transition = Transition(); public var autoClearAfter: Double?
    public init(name: String, slide: Data) { self.name = name; self.slide = slide }
}

/// Everything a slide, macro, calendar entry, timeline cue, MIDI note or network call can do.
public enum Command: Codable, Hashable, Sendable {
    case clear(OutputLayer), clearAll, clearGroup(UUID), look(UUID), stageLayout(screen: UUID, layout: UUID), macro(id: String, name: String)
    case timer(UUID, TimerCommand), showTimer(UUID, on: Bool), adjustTimer(UUID, by: Double), prop(UUID, on: Bool)
    case media(MediaItem), audio(MediaItem), videoInput(UUID), slide(presentation: String, cue: String), nextSlide, previousSlide
    case timeline(presentation: String, play: Bool), record(Bool), midi([UInt8])
    /// A playlist of the DJ panel: `press` does what its shortcut does, `play` always starts a track.
    case playlist(UUID, PlaylistCommand)
    /// No longer offered and does nothing. Lists saved earlier may still hold them, and must stay readable.
    case message(UUID, tokens: [String: String]), hideMessage(UUID), stageMessage(String)
    public enum TimerCommand: String, Codable, Sendable { case start, stop, reset }
    public enum PlaylistCommand: String, Codable, Sendable { case press, play }
}
public struct MacroSpec: Codable, Identifiable, Hashable, Sendable {
    /// String identifier, because .pro files refer to macros by theirs.
    public var id = UUID().uuidString; public var name: String; public var color = ProColor(0.4, 0.4, 0.45); public var symbol = "square.stack.3d.up"
    public var collection = "Default"; public var commands: [Command] = []
    public init(name: String) { self.name = name }
}
public struct ClearGroupSpec: Codable, Identifiable, Hashable, Sendable {
    public var id = UUID(); public var name: String; public var symbol = "xmark.circle.fill"; public var layers: Set<OutputLayer>; public var stopsTimelines = true
    public init(name: String, layers: Set<OutputLayer>) { self.name = name; self.layers = layers }
}

public struct ThemeReference: Codable, Hashable, Sendable { public var theme: String; public var slideID: String
    public init(theme: String, slideID: String) { self.theme = theme; self.slideID = slideID } }

/// How an output that is sent as an NDI signal looks to its receivers. Its size is that of the screen.
public struct NDISignal: Codable, Hashable, Sendable {
    /// See-through parts travel with the picture. Straight keeps colours at full strength, premultiplied has them darkened already.
    public enum Alpha: String, Codable, CaseIterable, Sendable { case none, straight, premultiplied }
    /// Frames per second as a fraction, because television counts 60000 in 1001 seconds.
    public var rateN = 60, rateD = 1
    public var alpha = Alpha.none, sendsSound = false
    /// Receivers in other groups do not see it. Empty: everyone does.
    public var groups = ""
    public init(rateN: Int = 60, rateD: Int = 1) { self.rateN = rateN; self.rateD = rateD }
    public init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self), n = NDISignal()
        rateN = max(1, try c.decodeIfPresent(Int.self, forKey: .rateN) ?? n.rateN); rateD = max(1, try c.decodeIfPresent(Int.self, forKey: .rateD) ?? n.rateD)
        alpha = (try? c.decodeIfPresent(Alpha.self, forKey: .alpha)) ?? .none; sendsSound = try c.decodeIfPresent(Bool.self, forKey: .sendsSound) ?? false
        groups = try c.decodeIfPresent(String.self, forKey: .groups) ?? ""
    }
    public var rate: Double { Double(rateN) / Double(rateD) }
}
public struct OutputTarget: Codable, Hashable, Sendable {
    public enum Kind: Codable, Hashable, Sendable { case none, display(id: UInt32, name: String), window, ndi(name: String), syphon(name: String) }
    public var kind: Kind = .none; public var frame = ProRect(0, 0, 1, 1); public var delayFrames = 0
    /// Corner offsets in unit space: top-left, top-right, bottom-right, bottom-left.
    public var corners: [ProSize] = Array(repeating: ProSize(0, 0), count: 4); public var cornersEnabled = false
    public var red = 0.0, green = 0.0, blue = 0.0, gamma = 0.0, black = 0.0; public var alphaKey = false
    /// Finds the display again after it was unplugged; without it the name is used.
    public var displayUUID: String?
    /// Used when `kind` is `ndi`. Nil: the usual settings.
    public var ndi: NDISignal?
    public init() {}
}
public struct ScreenSpec: Codable, Identifiable, Hashable, Sendable {
    public enum Arrangement: Codable, Hashable, Sendable { case single, mirror, grid(rows: Int, columns: Int), edgeBlend(overlap: Double) }
    public var id = UUID(); public var name: String; public var isStage: Bool; public var size = ProSize(1920, 1080); public var arrangement = Arrangement.single
    public var outputs: [OutputTarget] = [OutputTarget()]; public var background = ProColor.black; public var stageLayout: UUID?
    public init(name: String, isStage: Bool = false) { self.name = name; self.isStage = isStage }
}
public struct LookSpec: Codable, Identifiable, Hashable, Sendable {
    public struct Screen: Codable, Hashable, Sendable {
        public var layers = Set(OutputLayer.allCases).subtracting([.mask]); public var theme: ThemeReference?; public var mask: UUID?
        public init() {}
    }
    public var id = UUID(); public var name: String; public var screens: [UUID: Screen] = [:]; public var transition = Transition(.dissolve, duration: 1)
    public init(name: String) { self.name = name }
    public func screen(_ id: UUID) -> Screen { screens[id] ?? Screen() }
}
public struct MaskSpec: Codable, Identifiable, Hashable, Sendable { public var id = UUID(); public var name: String; public var slide: Data
    public init(name: String, slide: Data) { self.name = name; self.slide = slide } }
public struct StageLayoutSpec: Codable, Identifiable, Hashable, Sendable {
    public enum Content: Codable, Hashable, Sendable {
        case text(String), currentSlideText, nextSlideText, currentSlideImage, nextSlideImage, currentNotes, nextNotes, clock, timer(UUID)
        case videoCountdown, audioCountdown, stageMessage, screenPreview(UUID), groupName, slideCount, presentationName, chordChart, timecode, captureStatus
    }
    public struct Box: Codable, Identifiable, Hashable, Sendable {
        public var id = UUID(); public var content: Content; public var frame: ProRect; public var font = "Helvetica Neue"; public var size = 80.0
        public var color = ProColor.white; public var alignment = ProElement.Alignment.center.rawValue; public var fitsText = true
        /// With `fitsText`: `size` is the biggest the words get. `growsText`: they may get bigger too. `smallest`: but never smaller than this. Optional, so older files stay readable.
        public var growsText: Bool?, smallest: Double?
        public init(_ content: Content, frame: ProRect) { self.content = content; self.frame = frame }
    }
    public var id = UUID(); public var name: String; public var size = ProSize(1920, 1080); public var background = ProColor.black; public var boxes: [Box] = []
    public init(name: String) { self.name = name }
}
public struct NamedColor: Codable, Hashable, Sendable { public var name: String; public var color: ProColor; public var key: String?
    public init(_ name: String, _ color: ProColor, key: String? = nil) { self.name = name; self.color = color; self.key = key } }
