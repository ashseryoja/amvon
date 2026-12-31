import AppKit
import SwiftUI

/// Reads and sets what a horizontal scroll view shows. SwiftUI itself can do that only from macOS 15 on.
@MainActor final class StripScroll {
    fileprivate weak var view: NSView?
    private var area: NSScrollView? { view?.enclosingScrollView }
    /// The part that is seen, in points of the content.
    var visible: ClosedRange<Double>? { area.map { let b = $0.contentView.bounds; return b.minX...max(b.minX, b.maxX) } }
    func begin(at x: Double) {
        guard let area else { return }
        area.window?.contentView?.layoutSubtreeIfNeeded() // after a zoom the content first takes its new width
        area.contentView.scroll(to: CGPoint(x: min(x, max(0, (area.documentView?.frame.width ?? 0) - area.contentView.bounds.width)), y: area.contentView.bounds.minY)); area.reflectScrolledClipView(area.contentView)
    }
    func follow(_ x: Double, from was: Double?) { if let v = visible, let to = StripMath.following(x, from: was, visible: v) { begin(at: to) } }
}
extension View {
    /// Stands on the content of the scroll view.
    func scrolled(by s: StripScroll) -> some View { background(Hook(scroll: s)) }
}
private struct Hook: NSViewRepresentable {
    let scroll: StripScroll
    func makeNSView(context: Context) -> NSView { let v = NSView(); scroll.view = v; return v }
    func updateNSView(_ v: NSView, context: Context) { scroll.view = v }
}
