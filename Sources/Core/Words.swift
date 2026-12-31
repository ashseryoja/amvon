import Foundation

// Names that menus, inspectors, panels and the web remote show for the same things. Each stands here once.

public extension OutputLayer {
    var title: String {
        switch self { case .mask: "Mask"; case .timers: "Timers"; case .props: "Props"; case .announcements: "Announcements"; case .slide: "Slide"; case .media: "Media"; case .videoInput: "Video input"; case .audio: "Audio" }
    }
    /// Layers that can be cleared: a mask belongs to a look.
    static let clearable = allCases.filter { $0 != .mask }
}

/// Where a picture or video is shown. In the item it is `isForeground`.
public enum MediaPlace: CaseIterable, Sendable {
    case behind, instead
    public init(isForeground: Bool) { self = isForeground ? .instead : .behind }
    public var isForeground: Bool { self == .instead }
    public var title: String { switch self { case .behind: "Behind the words"; case .instead: "Instead of the words" } }
}
public extension MediaEnd {
    /// What an item does at its end now, also when it stops after some rounds.
    static func now(_ i: MediaItem) -> String {
        if i.kind != .image, i.playback == .loop, let n = i.settings.loopCount { return "Loop \(n) times" }
        return MediaEnd(i).title(i)
    }
}
public extension PlaybackMode {
    /// For settings that hold only the mode of files to come.
    func title(_ k: MediaItem.Kind) -> String { var i = MediaItem(name: "", path: "", kind: k); i.playback = self; return MediaEnd(i).title(i) }
}
