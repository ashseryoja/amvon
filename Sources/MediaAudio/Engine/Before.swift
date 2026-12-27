import Foundation
import Core

/// What a layer showed before the item that is on it now. A video that clears itself at its end gives the layer back to it.
struct Before {
    var media: LiveMedia
    /// Stays loaded while such a video runs, so it goes on from exactly where it stopped.
    var playback: MediaPlayback?
    var position = 0.0, plays = true
    @MainActor init(_ p: MediaPlayback) { media = LiveMedia(p.item); media.stamp = p.stamp; playback = p; position = p.position; plays = p.isPlaying }
}
extension MediaItem {
    /// It takes itself off the screen when it is over, so it only passes through.
    var leavesAtEnd: Bool { settings.clearsAtEnd && (playback != .loop || settings.loopCount != nil) }
}
