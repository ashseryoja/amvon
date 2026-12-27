import Foundation
import ProFormat

public extension MediaScaling {
    /// In the order a menu offers them.
    static let choices: [MediaScaling] = [.fill, .fit, .stretch, .fitWithBlur]
    var title: String { switch self { case .fit: "Scale to fit"; case .fill: "Scale to fill"; case .stretch: "Stretch to fill"; case .fitWithBlur: "Fit, blurred edges" } }
}
/// What becomes of an item at its end, as one choice. In the item it is a mode and two settings.
public enum MediaEnd: CaseIterable, Sendable {
    case loop, hold, clear, next
    public init(_ i: MediaItem) {
        switch i.playback {
        case .next: self = .next
        case .loop: self = i.kind == .image ? .hold : .loop
        case .stop: self = i.kind == .video && i.settings.clearsAtEnd ? .clear : .hold
        }
    }
    /// `inList`: something can follow, as in a playlist of the bins. On a slide nothing does.
    public static func choices(_ k: MediaItem.Kind, inList: Bool = true) -> [MediaEnd] {
        let all: [MediaEnd] = switch k { case .video: [.loop, .hold, .clear, .next]; case .audio: [.loop, .hold, .next]; case .image: [.hold, .next]; case .input: [] }
        return inList ? all : k == .image ? [] : all.filter { $0 != .next }
    }
    public func title(_ i: MediaItem) -> String {
        switch self {
        case .loop: "Loop endlessly"
        case .hold: i.kind == .image ? "Stay on screen" : i.kind == .audio ? "Play once" : "Play once and hold"
        case .clear: "Play once and clear"
        case .next: i.kind == .image ? "Next one after \((i.settings.stillDuration ?? 10).formatted()) s" : "Play the next one"
        }
    }
    public func apply(to i: inout MediaItem) {
        switch self {
        case .loop: i.playback = .loop; if i.settings.loopCount != nil { i.settings.loopCount = nil }
        case .hold: i.playback = i.kind == .image ? .loop : .stop; if i.settings.clearsAtEnd { i.settings.clearsAtEnd = false }
        case .clear: i.playback = .stop; i.settings.clearsAtEnd = true
        case .next: i.playback = .next
        }
    }
}

/// Size, times and end of media as a slide stores them.
public extension ProAction {
    /// The file this action starts, with the settings it has on the slide; also when the file is not on this Mac.
    var mediaItem: MediaItem? {
        guard kind == .media, let m = media, let u = m.url else { return nil }
        var i = MediaItem(name: u.deletingPathExtension().lastPathComponent, path: u.path, kind: m.content == .audio ? .audio : m.content == .video ? .video : .image)
        readMedia(into: &i); return i
    }
    internal func readMedia(into item: inout MediaItem) {
        guard let m = media else { return }
        item.isForeground = raw.message(20)?.int(10) == 1
        let kind = m.content == .audio ? 4 : m.content == .video ? 6 : 5, at = m.content == .audio ? (0, 1, 2) : (1, 2, 3)
        if let d = m.raw.at(kind, at.0) { item.scaling = d.bool(16) ? .fitWithBlur : [1: .fill, 2: .stretch][d.int(1) ?? 0] ?? .fit }
        guard m.content != .image else { return }
        item.volume = m.raw.at(kind, at.1)?.double(1) ?? 1
        let t = m.raw.at(kind, at.2), mode = t?.int(12) ?? 0
        item.playback = mode == 0 ? .stop : .loop
        if mode == 2, let n = t?.int(14), n > 0 { item.settings.loopCount = n }
        // Sounds of slides play once unless the slide says otherwise, which the options record.
        else if mode != 0, m.content == .audio { item.options = item.settings }
        if m.content == .video, [2, 4].contains(m.raw.at(6, 4)?.int(4) ?? 0) { item.settings.clearsAtEnd = true }
        item.inPoint = t?.double(2) ?? 0
        if let end = t?.double(3), end > item.inPoint, abs(end - (raw.double(8) ?? 0)) > 0.05 { item.outPoint = end }
    }
    /// Stores the size and the end of `item` on the slide. Everything else about the media stays as it is.
    mutating func writeMediaChoices(_ item: MediaItem) {
        guard var m = media, let old = mediaItem else { return }
        let kind = m.content == .audio ? 4 : m.content == .video ? 6 : 5
        if m.content != .audio, item.scaling != old.scaling {
            m.raw.edit([kind, 1]) { $0.set(1, int: [MediaScaling.fill: 1, .stretch: 2][item.scaling]); $0.set(16, bool: item.scaling == .fitWithBlur) }
        }
        let end = MediaEnd(item), count = item.playback == .loop ? item.settings.loopCount : nil
        if m.content != .image, end != MediaEnd(old) || count != (old.playback == .loop ? old.settings.loopCount : nil) {
            m.raw.edit([kind, m.content == .audio ? 2 : 3]) { $0.set(12, int: end != .loop ? nil : count == nil ? 1 : 2); $0.set(14, int: count) }
            if m.content == .video { m.raw.edit([6, 4]) { $0.set(4, int: end == .clear ? 2 : nil) } }
        }
        if m.raw != media?.raw { media = m }
    }
}
