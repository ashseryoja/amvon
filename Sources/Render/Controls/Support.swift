import AppKit
import Core
import SwiftUI

public extension Store where Item: Identifiable {
    subscript(id id: Item.ID) -> Item? { items.first { $0.id == id } }
    /// Reads and writes one item. After a deletion it keeps showing the last version and writes nothing.
    func binding(_ item: Item) -> Binding<Item> {
        Binding(get: { self[id: item.id] ?? item }, set: { new in if let i = self.items.firstIndex(where: { $0.id == item.id }) { self.items[i] = new } })
    }
    /// Moves an item up or down among those that are shown together.
    func move(_ id: Item.ID, by d: Int, among: (Item) -> Bool = { _ in true }) {
        guard let from = items.firstIndex(where: { $0.id == id }) else { return }
        let peers = items.indices.filter { among(items[$0]) }
        guard let p = peers.firstIndex(of: from), peers.indices.contains(p + d) else { return }
        items.swapAt(from, peers[p + d])
    }
    /// Moves an item in front of another, or to the end.
    func move(_ id: Item.ID, before other: Item.ID?) {
        guard id != other, let from = items.firstIndex(where: { $0.id == id }) else { return }
        var list = items; let item = list.remove(at: from)
        list.insert(item, at: other.flatMap { o in list.firstIndex { $0.id == o } } ?? list.count)
        items = list
    }
}

/// Gives a window its own Undo, so that ⌘Z there does not reach into the open presentation: the app's menu asks the window's delegate.
public struct WindowUndo: NSViewRepresentable {
    let manager: @MainActor () -> UndoManager?
    public init(_ manager: @escaping @MainActor () -> UndoManager?) { self.manager = manager }
    public final class Hook: NSView, NSWindowDelegate {
        var manager: @MainActor () -> UndoManager? = { nil }
        public override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if let w = window, w.delegate == nil { w.delegate = self } }
        public func windowWillReturnUndoManager(_ w: NSWindow) -> UndoManager? { manager() }
    }
    public func makeNSView(context: Context) -> Hook { let h = Hook(); h.manager = manager; return h }
    public func updateNSView(_ v: Hook, context: Context) { v.manager = manager }
}
