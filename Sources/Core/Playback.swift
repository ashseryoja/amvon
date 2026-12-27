import Foundation

/// Where a playing file is, in seconds from its start.
public struct PlaybackStatus: Equatable, Sendable {
    public var position: Double, duration: Double?, isPlaying: Bool
    public init(position: Double, duration: Double?, isPlaying: Bool) { self.position = position; self.duration = duration; self.isPlaying = isPlaying }
}
public enum PlaybackAction: Hashable, Sendable { case play, pause, toggle, seek(Double), skip(Double) }

/// Transport for whatever is on the `media` and `audio` layers. Implemented by MediaAudio, used by remote control and timelines.
@MainActor public protocol PlaybackController: AnyObject {
    /// Nil when the layer is empty or has nothing that plays, such as a still picture.
    func playback(_ layer: OutputLayer) -> PlaybackStatus?
    @discardableResult func perform(_ action: PlaybackAction, on layer: OutputLayer) -> Bool
}
