import AppKit
import ObjectiveC
import SwiftUI

/// Drags things with made-up events in a window nobody sees: from the click to where they land. Shared by the tests of all modules.
@MainActor public final class DragRig {
    public let window: NSWindow, view: NSView
    private let height: Double
    public init<V: View>(_ v: V, _ size: CGSize) {
        _ = NSApplication.shared; height = size.height
        window = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: size.width, height: size.height), styleMask: [.borderless], backing: .buffered, defer: false)
        view = NSHostingView(rootView: v.frame(width: size.width, height: size.height)); window.isReleasedWhenClosed = false; window.contentView = view; window.orderBack(nil)
    }
    public func close() { window.close() }
    public func rest(_ ms: Int = 40) async { try? await Task.sleep(for: .milliseconds(ms)); view.layoutSubtreeIfNeeded() }

    /// Picks up what lies at `p`, counted from the top left. Nil when nothing there can be dragged.
    public func pick(_ p: CGPoint) async -> [NSPasteboardWriting]? {
        Hand.open(); defer { Hand.close() }
        func send(_ t: NSEvent.EventType, _ x: Double) async { window.sendEvent(NSEvent.mouseEvent(with: t, location: NSPoint(x: x, y: height - p.y), modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: window.windowNumber, context: nil, eventNumber: 1, clickCount: 1, pressure: 1)!); await rest() }
        await rest(); await send(.leftMouseDown, p.x); for d in [6.0, 14, 30] { await send(.leftMouseDragged, p.x + d) }; await send(.leftMouseUp, p.x + 30)
        return Hand.items.isEmpty ? nil : Hand.items
    }
    /// Lets things go over `p`, as macOS does it. False when nobody there takes them.
    public func drop(_ items: [NSPasteboardWriting], at p: CGPoint) async -> Bool {
        let d = Carried(items, at: NSPoint(x: p.x, y: height - p.y), in: window); defer { d.draggingPasteboard.releaseGlobally() }
        guard let t = target(view, d) else { return false }
        guard !t.draggingEntered(d).isEmpty, !t.draggingUpdated(d).isEmpty else { t.draggingExited(d); return false }
        let done = t.prepareForDragOperation(d) && t.performDragOperation(d); await rest(); return done
    }
    public func drag(_ from: CGPoint, to: CGPoint) async -> Bool {
        guard let items = await pick(from) else { return false }
        defer { Hand.letGo() }; return await drop(items, at: to)
    }
    /// The view macOS would ask: the one in front that takes one of the types.
    private func target(_ v: NSView, _ d: Carried) -> NSView? {
        for s in v.subviews.reversed() where !s.isHidden { if let t = target(s, d) { return t } }
        return v.bounds.contains(v.convert(d.draggingLocation, from: nil)) && d.draggingPasteboard.availableType(from: v.registeredDraggedTypes) != nil ? v : nil
    }
    /// The places that take something, from the top left, in the order they are read.
    public var areas: [CGRect] {
        func all(_ v: NSView) -> [NSView] { (v.registeredDraggedTypes.isEmpty ? [] : [v]) + v.subviews.flatMap(all) }
        return all(view).map { v in let r = v.convert(v.bounds, to: nil); return CGRect(x: r.minX, y: height - r.maxY, width: r.width, height: r.height) }.sorted { ($0.minY.rounded(), $0.minX) < ($1.minY.rounded(), $1.minX) }
    }
}
/// What was picked up, caught before macOS begins a real drag.
@MainActor private enum Hand {
    static var items: [NSPasteboardWriting] = [], source: NSDraggingSource?, session = NSDraggingSession()
    private static var users = 0
    static func open() { items = []; users += 1; if users == 1 { swap() } }
    static func close() { users -= 1; if users == 0 { swap() } }
    private static func swap() { method_exchangeImplementations(class_getInstanceMethod(NSView.self, #selector(NSView.beginDraggingSession(with:event:source:)))!, class_getInstanceMethod(NSView.self, #selector(NSView.rigBegin(with:event:source:)))!) }
    static func letGo() { source?.draggingSession?(session, endedAt: .zero, operation: .move); source = nil; items = [] }
}
extension NSView {
    @objc dynamic func rigBegin(with items: [NSDraggingItem], event: NSEvent, source: NSDraggingSource) -> NSDraggingSession { Hand.items = items.compactMap { $0.item as? NSPasteboardWriting }; Hand.source = source; Hand.session = NSDraggingSession(); return Hand.session }
}
/// The same things as they hang on the pointer over a view.
@MainActor private final class Carried: NSObject, NSDraggingInfo {
    let draggingPasteboard = NSPasteboard(name: .init("amvon-drag-\(UUID().uuidString)")), draggingDestinationWindow: NSWindow?, draggingLocation: NSPoint
    init(_ items: [NSPasteboardWriting], at p: NSPoint, in w: NSWindow) { draggingDestinationWindow = w; draggingLocation = p; super.init(); draggingPasteboard.clearContents(); draggingPasteboard.writeObjects(items) }
    let draggingSourceOperationMask: NSDragOperation = [.move, .copy, .generic], draggedImageLocation = NSPoint.zero, draggedImage: NSImage? = nil, draggingSource: Any? = nil, draggingSequenceNumber = 1
    var draggingFormation = NSDraggingFormation.none, animatesToDestination = false, numberOfValidItemsForDrop = 1; let springLoadingHighlight = NSSpringLoadingHighlight.none
    func slideDraggedImage(to p: NSPoint) {}
    func resetSpringLoading() {}
    func enumerateDraggingItems(options: NSDraggingItemEnumerationOptions, for v: NSView?, classes: [AnyClass], searchOptions: [NSPasteboard.ReadingOptionKey: Any], using: (NSDraggingItem, Int, UnsafeMutablePointer<ObjCBool>) -> Void) {}
}
