import AppKit

public extension NSWindow {
    /// Keeps the window from getting too small, and opens it where and as large as it was left. `name`: what this is remembered under.
    func keepPlace(_ name: String, smallest: CGSize) {
        contentMinSize = smallest
        // The name is taken while another window like it is open: this one goes beside it.
        if WindowPlace.isRemembered, !setFrameAutosaveName(name), setFrameUsingName(name) { setFrameOrigin(CGPoint(x: frame.minX + 24, y: frame.minY - 24)) }
        let fit = WindowPlace.fitting(frame, smallest: frameRect(forContentRect: CGRect(origin: .zero, size: smallest)).size, on: NSScreen.screens.map(\.visibleFrame))
        if fit != frame { setFrame(fit, display: false) }
    }
}
@MainActor public enum WindowPlace {
    /// Set by the app. Tests and pictures begin with the same windows every time.
    public static var isRemembered = false
    /// Where a window can be seen and moved. Its screen may be gone since: then it opens in the middle of the first one.
    static func fitting(_ f: CGRect, smallest: CGSize, on screens: [CGRect]) -> CGRect {
        let size = CGSize(width: max(f.width, smallest.width), height: max(f.height, smallest.height)), f = CGRect(x: f.minX, y: f.maxY - size.height, width: size.width, height: size.height)
        // The upper edge is what a window is moved by.
        let bar = CGRect(x: f.minX, y: f.maxY - 28, width: f.width, height: 28)
        if screens.contains(where: { let seen = $0.intersection(bar); return seen.width >= 120 && seen.height >= 20 }) { return f }
        guard let s = screens.first else { return f }
        let w = min(size.width, max(s.width, smallest.width)), h = min(size.height, max(s.height, smallest.height))
        return CGRect(x: (s.midX - w / 2).rounded(), y: (s.midY - h / 2).rounded(), width: w, height: h)
    }
}
