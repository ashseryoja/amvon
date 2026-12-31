import SwiftUI
import Core

/// The rows of a list, or of a part of it: each can be dragged to another place and has the same menu.
public struct ItemRows<Item: NamedItem, Row: View, Extra: View>: View {
    let list: EditedList<Item>, kind: String, among: (Item) -> Bool, duplicate: (UUID) -> Void, delete: (Item) -> Void, extra: (Item) -> Extra, row: (Item) -> Row
    /// `among`: which of the items are shown together, `kind`: what tells them from the others while they are dragged. `extra`: what else the menu offers.
    public init(_ list: EditedList<Item>, kind: String = "", among: @escaping (Item) -> Bool = { _ in true }, duplicate: @escaping (UUID) -> Void, delete: @escaping (Item) -> Void, @ViewBuilder extra: @escaping (Item) -> Extra, @ViewBuilder row: @escaping (Item) -> Row) {
        self.list = list; self.kind = kind; self.among = among; self.duplicate = duplicate; self.delete = delete; self.extra = extra; self.row = row
    }
    public var body: some View {
        let shown = list.items.filter(among), ids = shown.map(\.id.uuidString)
        ForEach(shown) { i in
            row(i).reorderable("\(list.noun)\(kind)", i.id.uuidString, among: ids) { id, before in if let id = UUID(uuidString: id) { list.move(id, before: before.flatMap(UUID.init)) } }
                .contextMenu { extra(i); ItemMenu(list, i, among: among, duplicate: duplicate, delete: delete) }
        }
    }
}
public extension ItemRows where Extra == EmptyView {
    init(_ list: EditedList<Item>, kind: String = "", among: @escaping (Item) -> Bool = { _ in true }, duplicate: @escaping (UUID) -> Void, delete: @escaping (Item) -> Void, @ViewBuilder row: @escaping (Item) -> Row) {
        self.init(list, kind: kind, among: among, duplicate: duplicate, delete: delete, extra: { _ in EmptyView() }, row: row)
    }
}
/// What can be done with an item of a list, for its row and for the menu beside its name.
public struct ItemMenu<Item: NamedItem>: View {
    let list: EditedList<Item>, item: Item, among: (Item) -> Bool, duplicate: (UUID) -> Void, delete: (Item) -> Void
    public init(_ list: EditedList<Item>, _ item: Item, among: @escaping (Item) -> Bool = { _ in true }, duplicate: @escaping (UUID) -> Void, delete: @escaping (Item) -> Void) {
        self.list = list; self.item = item; self.among = among; self.duplicate = duplicate; self.delete = delete
    }
    public var body: some View {
        let peers = list.items.filter(among)
        Button("Move up") { list.move(item.id, by: -1, among: among) }.disabled(item.id == peers.first?.id)
        Button("Move down") { list.move(item.id, by: 1, among: among) }.disabled(item.id == peers.last?.id)
        Divider(); Button("Duplicate") { duplicate(item.id) }
        Button("Delete") { delete(item) }.disabled(!list.canDelete)
    }
}
