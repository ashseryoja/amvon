import AppKit
import ObjectiveC
import SwiftUI
import Testing
import UniformTypeIdentifiers
@testable import Render

/// What was picked up, caught before macOS begins a real drag.
@MainActor private enum Hand {
    static var items: [NSPasteboardWriting] = [], source: NSDraggingSource?, session = NSDraggingSession()
    static func letGo() { source?.draggingSession?(session, endedAt: .zero, operation: .move); source = nil; items = [] }
}
extension NSView {
    @objc dynamic func amvonTestBegin(with items: [NSDraggingItem], event: NSEvent, source: NSDraggingSource) -> NSDraggingSession { Hand.items = items.compactMap { $0.item as? NSPasteboardWriting }; Hand.source = source; Hand.session = NSDraggingSession(); return Hand.session }
}
/// The same things as they hang on the pointer over a view.
@MainActor private final class Carried: NSObject, NSDraggingInfo {
    let draggingPasteboard = NSPasteboard(name: .init("amvon-drag-\(UUID().uuidString)")), draggingDestinationWindow: NSWindow?, draggingLocation: NSPoint
    init(at p: NSPoint, in w: NSWindow) { draggingDestinationWindow = w; draggingLocation = p; super.init(); draggingPasteboard.clearContents(); draggingPasteboard.writeObjects(Hand.items) }
    let draggingSourceOperationMask: NSDragOperation = [.move, .copy, .generic], draggedImageLocation = NSPoint.zero, draggedImage: NSImage? = nil, draggingSource: Any? = nil, draggingSequenceNumber = 1
    var draggingFormation = NSDraggingFormation.none, animatesToDestination = false, numberOfValidItemsForDrop = 1; let springLoadingHighlight = NSSpringLoadingHighlight.none
    func slideDraggedImage(to p: NSPoint) {}
    func resetSpringLoading() {}
    func enumerateDraggingItems(options: NSDraggingItemEnumerationOptions, for v: NSView?, classes: [AnyClass], searchOptions: [NSPasteboard.ReadingOptionKey: Any], using: (NSDraggingItem, Int, UnsafeMutablePointer<ObjCBool>) -> Void) {}
}

/// Drags items of a list with made-up events, in a window nobody sees: from the click to where they land.
@Suite(.serialized) @MainActor struct Dropping {
    @MainActor final class Box: ObservableObject { @Published var list = ["a", "b", "c"]; var joined: String? }
    struct Page: View {
        @ObservedObject var box: Box
        var body: some View {
            VStack(spacing: 0) {
                Color.gray.frame(height: 30).takesDragged("row") { box.joined = $0 }
                VStack(spacing: 10) {
                    ForEach(box.list, id: \.self) { r in
                        Button(action: {}) { Text(r).frame(width: 200, height: 30).background(.gray) }.buttonStyle(.plain)
                            .reorderable("row", r, among: box.list, gap: 10) { id, next in guard id != next else { return }; box.list.removeAll { $0 == id }; box.list.insert(id, at: next.flatMap(box.list.firstIndex) ?? box.list.count) }
                    }
                }.padding(.top, 10)
                Color.gray.frame(width: 200, height: 30).onTapGesture {}.reorderable("timer", "t", among: ["t"]) { _, _ in }.padding(.top, 10)
            }.frame(width: 200, height: 200, alignment: .top)
        }
    }
    /// The heading takes 0…30, the rows 40…70, 80…110 and 120…150, and something of another kind 160…190.
    @Test func itemsLandWhereTheLineIs() async throws {
        _ = NSApplication.shared
        let real = class_getInstanceMethod(NSView.self, #selector(NSView.beginDraggingSession(with:event:source:)))!, ours = class_getInstanceMethod(NSView.self, #selector(NSView.amvonTestBegin(with:event:source:)))!
        method_exchangeImplementations(real, ours); defer { method_exchangeImplementations(real, ours) }
        let box = Box(), w = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: 200, height: 200), styleMask: [.borderless], backing: .buffered, defer: false), v = NSHostingView(rootView: Page(box: box)); w.isReleasedWhenClosed = false; w.contentView = v; w.orderBack(nil); defer { w.close() }
        func rest() async { try? await Task.sleep(for: .milliseconds(40)); v.layoutSubtreeIfNeeded() }
        func send(_ t: NSEvent.EventType, _ x: Double, _ y: Double) async { w.sendEvent(NSEvent.mouseEvent(with: t, location: NSPoint(x: x, y: 200 - y), modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime, windowNumber: w.windowNumber, context: nil, eventNumber: 1, clickCount: 1, pressure: 1)!); await rest() }
        /// The view that macOS would ask: the one in front that takes one of the types.
        func target(_ x: NSView, _ d: Carried) -> NSView? {
            for s in x.subviews.reversed() { if let t = target(s, d) { return t } }
            return x.bounds.contains(x.convert(d.draggingLocation, from: nil)) && d.draggingPasteboard.availableType(from: x.registeredDraggedTypes) != nil ? x : nil
        }
        func drag(_ from: Double, to y: Double) async -> Bool {
            defer { Hand.letGo() }; await rest(); await send(.leftMouseDown, 60, from); for x in [66.0, 74, 90] { await send(.leftMouseDragged, x, from) }; await send(.leftMouseUp, 90, from)
            let d = Carried(at: NSPoint(x: 100, y: 200 - y), in: w); defer { d.draggingPasteboard.releaseGlobally() }
            guard let t = target(v, d) else { return false }
            guard !t.draggingEntered(d).isEmpty, !t.draggingUpdated(d).isEmpty else { t.draggingExited(d); return false }
            let done = t.prepareForDragOperation(d) && t.performDragOperation(d); await rest(); return done
        }
        await rest(); await rest()
        #expect(await drag(55, to: 145)); #expect(box.list == ["b", "c", "a"], "the lower half of the last one: last")
        #expect(await drag(135, to: 45)); #expect(box.list == ["a", "b", "c"], "the upper half of the first one: first")
        #expect(await drag(135, to: 73)); #expect(box.list == ["a", "c", "b"], "the gap belongs to the rows beside it")
        #expect(await drag(95, to: 90)); #expect(box.list == ["a", "c", "b"], "on itself nothing changes")
        #expect(await drag(135, to: 15)); #expect(box.joined == "b" && box.list == ["a", "c", "b"])
        #expect(await !drag(175, to: 95), "something else does not belong here"); #expect(box.list == ["a", "c", "b"])
    }
}
