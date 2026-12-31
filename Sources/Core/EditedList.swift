import Foundation
import SwiftUI

/// Something that stands in a list under a name.
public protocol NamedItem: Codable, Identifiable, Equatable where ID == UUID { var id: UUID { get set }; var name: String { get set } }
extension ScreenSpec: NamedItem {}
extension LookSpec: NamedItem {}
extension MaskSpec: NamedItem {}
extension StageLayoutSpec: NamedItem {}

/// A list as a window changes it: the same actions for every list, and each of them can be taken back in that window.
@MainActor public struct EditedList<Item: NamedItem> {
    public let store: Store<Item>, undo: UndoHub
    /// What one item is called in the menu, such as “mask”.
    public let noun: String
    /// The last item cannot be deleted.
    public let keepsOne: Bool
    public init(_ store: Store<Item>, _ noun: String, _ undo: UndoHub, keepsOne: Bool = false) { self.store = store; self.noun = noun; self.undo = undo; self.keepsOne = keepsOne }
    public var items: [Item] { store.items }
    public subscript(id: UUID?) -> Item? { id.flatMap { id in items.first { $0.id == id } } }

    /// `name`, or with a number when another item has it. What goes without a name stays so.
    public func free(_ name: String) -> String { name.isEmpty ? "" : name.free(among: items.map(\.name)) }
    /// Behind `other`, or last.
    @discardableResult public func add(_ item: Item, after other: UUID? = nil) -> UUID {
        var item = item; item.name = free(item.name)
        step("Add") { l in l.insert(item, at: other.flatMap { o in l.firstIndex { $0.id == o } }.map { $0 + 1 } ?? l.count) }
        return item.id
    }
    /// The copy stands behind the original. `change`: what is different about it besides its name.
    @discardableResult public func duplicate(_ id: UUID, _ change: (inout Item) -> Void = { _ in }) -> UUID? {
        guard var copy = self[id] else { return nil }
        copy.id = UUID(); copy.name = copy.name.isEmpty ? "" : free(copy.name + " copy"); change(&copy)
        step("Duplicate") { l in if let i = l.firstIndex(where: { $0.id == id }) { l.insert(copy, at: i + 1) } }
        return copy.id
    }
    public var canDelete: Bool { items.count > (keepsOne ? 1 : 0) }
    public func delete(_ id: UUID) { if canDelete { step("Delete") { $0.removeAll { $0.id == id } } } }
    /// In front of another, or to the end.
    public func move(_ id: UUID, before other: UUID?) { step("Move") { $0.move(id, before: other) } }
    /// Up or down among those that are shown together.
    public func move(_ id: UUID, by d: Int, among: (Item) -> Bool = { _ in true }) { step("Move") { $0.move(id, by: d, among: among) } }
    /// An empty name is refused.
    public func rename(_ id: UUID, _ name: String) {
        let name = name.trimmingCharacters(in: .whitespacesAndNewlines)
        if !name.isEmpty { step("Rename") { l in if let i = l.firstIndex(where: { $0.id == id }) { l[i].name = name } } }
    }
    /// What is dragged or typed in an editor: what follows at once is one step of undo.
    public func change(_ id: UUID, _ change: (inout Item) -> Void) {
        store.edit("Change \(noun)", undo, as: "\(id)") { l in if let i = l.firstIndex(where: { $0.id == id }) { change(&l[i]) } }
    }
    public func binding(_ item: Item) -> Binding<Item> { store.binding(item, "Change \(noun)", undo) }
    private func step(_ verb: String, _ change: (inout [Item]) -> Void) { undo.step { store.edit("\(verb) \(noun)", undo.lists, change) } }
}

public extension Array where Element: Identifiable {
    /// In front of another, or to the end.
    mutating func move(_ id: Element.ID, before other: Element.ID?) {
        guard id != other, let from = firstIndex(where: { $0.id == id }) else { return }
        let item = remove(at: from); insert(item, at: other.flatMap { o in firstIndex { $0.id == o } } ?? count)
    }
    /// Up or down among those that are shown together.
    mutating func move(_ id: Element.ID, by d: Int, among: (Element) -> Bool = { _ in true }) {
        let peers = indices.filter { among(self[$0]) }
        guard let p = peers.firstIndex(where: { self[$0].id == id }), peers.indices.contains(p + d) else { return }
        swapAt(peers[p], peers[p + d])
    }
}
public extension Array where Element: Equatable {
    /// The neighbour of an element, the last one at the end. With nothing chosen it begins at the end it comes from.
    func step(from e: Element?, by d: Int) -> Element? {
        guard let e, let i = firstIndex(of: e) else { return d > 0 ? first : last }
        return self[Swift.min(count - 1, Swift.max(0, i + d))]
    }
    /// What is chosen once an element is gone: the one behind it, or else the one before.
    func neighbour(of e: Element) -> Element? { firstIndex(of: e).flatMap { i in i + 1 < count ? self[i + 1] : i > 0 ? self[i - 1] : nil } }
}
public extension String {
    /// This name, or with a number when it is taken.
    func free(among used: [String]) -> String { var n = 2, name = self; while used.contains(name) { name = "\(self) \(n)"; n += 1 }; return name }
}
