import AppKit
import SwiftUI

/// The keys of a list in the main window. A click into the list takes them: arrows choose, Return opens, Delete removes, ⌘A takes everything, Escape gives them back to the slides.
/// As long as the list has them the slides leave exactly these to it. Everything else, Space above all, goes on driving the show.
@MainActor public final class ListKeys {
    public enum Key: Equatable, Sendable { case up, down, left, right, open, delete, all, leave }
    fileprivate weak var view: ListKeyView?
    public init() {}
    public func take() { if let v = view { v.window?.makeFirstResponder(v) } }
    public var hasThem: Bool { view.map { $0.window?.firstResponder === $0 } ?? false }
    /// To what has the keys when nobody else asks for them: the slides in the main window.
    public static func giveBack(_ w: NSWindow? = nil) { if let w = w ?? NSApp?.keyWindow { w.makeFirstResponder(w.initialFirstResponder) } }
    /// The key as a list understands it, and whether ⇧ extends the choice. Nil for all others.
    public static func key(_ e: NSEvent) -> (key: Key, extends: Bool)? {
        guard e.modifierFlags.isDisjoint(with: [.command, .control, .option]) else { return nil }
        let k: Key? = switch e.keyCode { case 126: .up; case 125: .down; case 123: .left; case 124: .right; case 36, 76: .open; case 51, 117: .delete; case 53: .leave; default: nil }
        return k.map { ($0, e.modifierFlags.contains(.shift)) }
    }
}
/// Holds the keys for a list; it is never seen and never clicked.
public final class ListKeyView: NSView {
    var press: (ListKeys.Key, _ extends: Bool) -> Void = { _, _ in }
    public override var acceptsFirstResponder: Bool { true }
    public override func hitTest(_ p: NSPoint) -> NSView? { nil }
    public override func keyDown(with e: NSEvent) {
        guard let k = ListKeys.key(e) else { return super.keyDown(with: e) }
        if k.key == .leave { ListKeys.giveBack(window) }
        press(k.key, k.extends)
    }
    public override func selectAll(_ s: Any?) { press(.all, false) }
}
public extension View {
    /// Gives a list its keys; call `keys.take()` when it is clicked.
    func listKeys(_ keys: ListKeys, _ press: @escaping (ListKeys.Key, _ extends: Bool) -> Void) -> some View { background(KeyHolder(keys: keys, press: press)) }
}
private struct KeyHolder: NSViewRepresentable {
    let keys: ListKeys, press: (ListKeys.Key, Bool) -> Void
    func makeNSView(context: Context) -> ListKeyView { let v = ListKeyView(); v.press = press; keys.view = v; return v }
    func updateNSView(_ v: ListKeyView, context: Context) { v.press = press; keys.view = v }
}
