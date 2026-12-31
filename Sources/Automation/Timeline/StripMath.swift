import Foundation

/// Where the strip of a timeline stands when it is zoomed or played.
enum StripMath {
    /// Points for one second when it is shown largest.
    static let largest = 400.0
    /// Points for one second after a zoom, or zero when everything fits: then the strip goes on fitting.
    static func zoomed(_ points: Double, by: Double, fitting: Double) -> Double { let n = points * by; return n <= fitting ? 0 : min(largest, n) }
    /// Where the strip begins so that what is in its middle stays there.
    static func keepingMiddle(of visible: ClosedRange<Double>, from old: Double, to new: Double) -> Double {
        let half = (visible.upperBound - visible.lowerBound) / 2; return max(0, (visible.lowerBound + half) * new / old - half)
    }
    /// Where the strip has to begin to show the playhead, or nil when it can stay. It turns the page when the head runs out of it, but stays where somebody has scrolled away to. `was`: where the head came from, nil when it was put there and should be seen.
    static func following(_ x: Double, from was: Double?, visible: ClosedRange<Double>) -> Double? {
        guard !visible.contains(x), was.map(visible.contains) ?? true else { return nil }
        return max(0, x - (visible.upperBound - visible.lowerBound) * 0.1)
    }
}
