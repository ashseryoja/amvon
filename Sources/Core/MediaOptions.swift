import Foundation
import ProFormat

/// Colour and focus adjustments. The defaults leave the picture untouched.
public struct MediaEffects: Codable, Hashable, Sendable {
    /// brightness −1…1, contrast and saturation 0…2 (1 = unchanged), hue in degrees, everything else 0…1.
    public var brightness = 0.0, contrast = 1.0, saturation = 1.0, hue = 0.0, blur = 0.0, tintAmount = 0.0, monochrome = 0.0, sepia = 0.0, vignette = 0.0
    public var tint = ProColor(0.13, 0.45, 0.75)
    public init() {}
    public var isNeutral: Bool { var n = MediaEffects(); n.tint = tint; return self == n }
    public init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        func v(_ k: CodingKeys, _ or: Double) throws -> Double { try c.decodeIfPresent(Double.self, forKey: k) ?? or }
        brightness = try v(.brightness, 0); contrast = try v(.contrast, 1); saturation = try v(.saturation, 1); hue = try v(.hue, 0); blur = try v(.blur, 0)
        tintAmount = try v(.tintAmount, 0); monochrome = try v(.monochrome, 0); sepia = try v(.sepia, 0); vignette = try v(.vignette, 0)
        tint = try c.decodeIfPresent(ProColor.self, forKey: .tint) ?? tint
    }
}

/// A named point in a file. Playing past it runs the command.
public struct MediaMarker: Codable, Identifiable, Hashable, Sendable {
    public var id = UUID(); public var time: Double; public var name: String; public var command: Command?
    public init(time: Double, name: String = "", command: Command? = nil) { self.time = time; self.name = name; self.command = command }
}

/// What a media item can do beyond the basic fields of `MediaItem`. Files saved before a field existed still load.
public struct MediaOptions: Codable, Hashable, Sendable {
    public var flipHorizontal = false, flipVertical = false
    public var effects = MediaEffects()
    /// Seconds by which the end of a loop dissolves into its start; 0 loops without overlap.
    public var softLoop = 0.0
    /// Plays a loop this many times, then stops. Nil loops until cleared.
    public var loopCount: Int?
    /// Leaves the layer when playback stops instead of holding the last picture.
    public var clearsAtEnd = false
    /// Nil uses the general transition.
    public var fadeIn: Double?, fadeOut: Double?
    /// How long a picture stays before the next one when its playback mode is `next`.
    public var stillDuration: Double?
    /// Named markers. `MediaItem.markers` holds the same times for modules that only draw them.
    public var markers: [MediaMarker] = []
    /// For `kind == .input`: the unique identifier of the audio device that belongs to the camera.
    public var audioDevice: String?
    public init() {}
    public init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        flipHorizontal = try c.decodeIfPresent(Bool.self, forKey: .flipHorizontal) ?? false; flipVertical = try c.decodeIfPresent(Bool.self, forKey: .flipVertical) ?? false
        effects = try c.decodeIfPresent(MediaEffects.self, forKey: .effects) ?? MediaEffects(); softLoop = try c.decodeIfPresent(Double.self, forKey: .softLoop) ?? 0
        loopCount = try c.decodeIfPresent(Int.self, forKey: .loopCount); clearsAtEnd = try c.decodeIfPresent(Bool.self, forKey: .clearsAtEnd) ?? false
        fadeIn = try c.decodeIfPresent(Double.self, forKey: .fadeIn); fadeOut = try c.decodeIfPresent(Double.self, forKey: .fadeOut); stillDuration = try c.decodeIfPresent(Double.self, forKey: .stillDuration)
        markers = try c.decodeIfPresent([MediaMarker].self, forKey: .markers) ?? []; audioDevice = try c.decodeIfPresent(String.self, forKey: .audioDevice)
    }
}

extension MediaItem {
    /// Reads as defaults when nothing was changed, and stores nothing in that case.
    public var settings: MediaOptions {
        get {
            var o = options ?? MediaOptions()
            // Lists made elsewhere may carry bare times only. The identifier follows from the time, so it stays the same on every read.
            if o.markers.isEmpty { o.markers = markers.map { t in var m = MediaMarker(time: t); m.id = UUID(uuidString: "A3100000-0000-4000-" + String(format: "%016llX", t.bitPattern).inserting("-", at: 4))!; return m } }
            return o
        }
        set { options = newValue == MediaOptions() ? nil : newValue; markers = newValue.markers.map(\.time) }
    }
}
extension MediaPlaylist {
    /// Cameras and capture devices live in this playlist as items of kind `.input`: `path` is the device identifier, and the item's `id` is what `Command.videoInput` and `LiveState.videoInput` refer to.
    public static let inputsID = UUID(uuidString: "A3100000-0000-4000-8000-000000000001")!
}
private extension String {
    func inserting(_ c: Character, at i: Int) -> String { var s = self; s.insert(c, at: s.index(s.startIndex, offsetBy: i)); return s }
}
