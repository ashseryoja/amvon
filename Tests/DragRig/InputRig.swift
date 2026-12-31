import AppKit
import SwiftUI

/// Clicks and types with made-up events in a window nobody sees, the way the mouse and the keyboard do it in the app. Points count from the top left.
@MainActor public final class InputRig {
    public let window: NSWindow, view: NSView
    public init<V: View>(_ v: V, _ size: CGSize) {
        _ = NSApplication.shared; let v = v.frame(width: size.width, height: size.height)
        window = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: size.width, height: size.height), styleMask: [.titled], backing: .buffered, defer: false); window.isReleasedWhenClosed = false
        // Without this SwiftUI takes the first click in such a window only as one that brings it to the front.
        if #available(macOS 15, *) { view = NSHostingView(rootView: v.allowsWindowActivationEvents(true)) } else { view = NSHostingView(rootView: v) }
        window.contentView = view; window.orderBack(nil)
    }
    public func close() { window.close() }
    public func rest(_ ms: Int = 60) async { try? await Task.sleep(for: .milliseconds(ms)); view.layoutSubtreeIfNeeded() }
    public func mouse(_ t: NSEvent.EventType, _ x: Double, _ y: Double, _ keys: NSEvent.ModifierFlags = [], clicks: Int = 1) async {
        window.sendEvent(NSEvent.mouseEvent(with: t, location: NSPoint(x: x, y: view.bounds.height - y), modifierFlags: keys, timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber, context: nil, eventNumber: 1, clickCount: clicks, pressure: 1)!); await rest(20)
    }
    public func click(_ x: Double, _ y: Double, _ keys: NSEvent.ModifierFlags = []) async { await mouse(.leftMouseDown, x, y, keys); await mouse(.leftMouseUp, x, y, keys); await rest() }
    public func drag(from a: CGPoint, to b: CGPoint, _ keys: NSEvent.ModifierFlags = []) async {
        await mouse(.leftMouseDown, a.x, a.y, keys); for i in 1...5 { await mouse(.leftMouseDragged, a.x + (b.x - a.x) * Double(i) / 5, a.y + (b.y - a.y) * Double(i) / 5, keys) }; await mouse(.leftMouseUp, b.x, b.y, keys); await rest()
    }
    /// `code` as the keyboard counts its keys: 126 and 125 are up and down, 36 is Return, 51 Delete, 53 Escape, 49 Space.
    public func key(_ code: UInt16, _ letters: String = "", _ keys: NSEvent.ModifierFlags = []) async {
        let e = NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: keys, timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber, context: nil, characters: letters, charactersIgnoringModifiers: letters, isARepeat: false, keyCode: code)!
        if keys.contains(.command) { _ = window.performKeyEquivalent(with: e) } else { window.sendEvent(e) }; await rest()
    }
    /// What the app's own menu does for the window that has the keyboard.
    public func undo() { window.delegate?.windowWillReturnUndoManager?(window)?.undo() }
    public func redo() { window.delegate?.windowWillReturnUndoManager?(window)?.redo() }
    public func all<V: NSView>(_ kind: V.Type) -> [V] { func find(_ v: NSView) -> [V] { ((v as? V).map { [$0] } ?? []) + v.subviews.flatMap(find) }; return find(view) }
}

public extension UndoManager {
    /// Lets the current event end, as it does between two clicks: what follows is a step of its own.
    @MainActor func endEvent() { for _ in 0..<100 where groupingLevel > 0 { Timer.scheduledTimer(withTimeInterval: 0.001, repeats: false) { _ in }; RunLoop.main.run(until: Date().addingTimeInterval(0.01)) } }
}
