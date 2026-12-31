import SwiftUI
import Core
import Render

/// The list beside an editor, the same for Looks, stage layouts and masks. A click gives it the keys: the arrows choose, Delete removes. Rows are dragged into another order.
struct SideList<Item: NamedItem, Add: View, Top: View, Extra: View, Trailing: View>: View {
    let title: String, list: EditedList<Item>, selected: UUID?, choose: (UUID) -> Void, duplicate: (UUID) -> Void, delete: (Item) -> Void
    let add: Add, top: Top, extra: (Item) -> Extra, trailing: (Item) -> Trailing
    @State private var keys = ListKeys()
    /// `top`: what stands above the list. `extra`: what else the menu of a row offers. `trailing`: small signs at its end.
    init(_ title: String, _ list: EditedList<Item>, selected: UUID?, choose: @escaping (UUID) -> Void, duplicate: @escaping (UUID) -> Void, delete: @escaping (Item) -> Void,
         @ViewBuilder add: () -> Add, @ViewBuilder top: () -> Top, @ViewBuilder extra: @escaping (Item) -> Extra, @ViewBuilder trailing: @escaping (Item) -> Trailing) {
        self.title = title; self.list = list; self.selected = selected; self.choose = choose; self.duplicate = duplicate; self.delete = delete; self.add = add(); self.top = top(); self.extra = extra; self.trailing = trailing
    }
    var body: some View {
        VStack(spacing: 0) {
            top; PanelHeader(title) { add }
            ScrollViewReader { scroll in
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 2) {
                        SideRows(list: list, duplicate: duplicate, delete: delete, extra: extra) { i in SideRow(i.name, selected: i.id == selected) { choose(i.id); keys.take() } trailing: { trailing(i) } }
                    }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
                }.onChange(of: selected) { if let selected { scroll.scrollTo(selected) } }
            }.listKeys(keys, in: list.items.map(\.id), chosen: selected, choose: choose, delete: { id in list[id].map(delete) })
        }.frame(width: 240)
    }
}
extension SideList where Top == EmptyView, Extra == EmptyView {
    init(_ title: String, _ list: EditedList<Item>, selected: UUID?, choose: @escaping (UUID) -> Void, duplicate: @escaping (UUID) -> Void, delete: @escaping (Item) -> Void, @ViewBuilder add: () -> Add, @ViewBuilder trailing: @escaping (Item) -> Trailing) {
        self.init(title, list, selected: selected, choose: choose, duplicate: duplicate, delete: delete, add: add, top: { EmptyView() }, extra: { _ in EmptyView() }, trailing: trailing)
    }
}
/// The rows of a list, or of a part of it: each can be dragged to another place and has the same menu.
struct SideRows<Item: NamedItem, Row: View, Extra: View>: View {
    let list: EditedList<Item>
    /// Which of the items are shown together, and what tells them from the others while they are dragged.
    var among: (Item) -> Bool = { _ in true }, kind = ""
    let duplicate: (UUID) -> Void, delete: (Item) -> Void
    @ViewBuilder let extra: (Item) -> Extra
    @ViewBuilder let row: (Item) -> Row
    var body: some View {
        let shown = list.items.filter(among), ids = shown.map(\.id.uuidString)
        ForEach(shown) { i in
            row(i).reorderable("\(list.noun)\(kind)", i.id.uuidString, among: ids) { id, before in if let id = UUID(uuidString: id) { list.move(id, before: before.flatMap(UUID.init)) } }
                .contextMenu { extra(i); ItemMenu(list: list, item: i, among: among, duplicate: duplicate, delete: delete) }
        }
    }
}
/// What can be done with an item of a list, for its row and for the menu beside its name.
struct ItemMenu<Item: NamedItem>: View {
    let list: EditedList<Item>, item: Item
    var among: (Item) -> Bool = { _ in true }
    let duplicate: (UUID) -> Void, delete: (Item) -> Void
    var body: some View {
        let peers = list.items.filter(among)
        Button("Move up") { list.move(item.id, by: -1, among: among) }.disabled(item.id == peers.first?.id)
        Button("Move down") { list.move(item.id, by: 1, among: among) }.disabled(item.id == peers.last?.id)
        Divider(); Button("Duplicate") { duplicate(item.id) }
        Button("Delete") { delete(item) }.disabled(!list.canDelete)
    }
}
struct SideRow<Trailing: View>: View {
    let title: String, selected: Bool, action: () -> Void, trailing: Trailing
    init(_ title: String, selected: Bool, action: @escaping () -> Void, @ViewBuilder trailing: () -> Trailing = { EmptyView() }) { self.title = title; self.selected = selected; self.action = action; self.trailing = trailing() }
    var body: some View {
        Button(action: action) { HStack(spacing: DS.Space.m) { Text(title).lineLimit(1); Spacer(minLength: 0); trailing }.dsRow(selected: selected) }.buttonStyle(.plain).help(title).accessibilityAddTraits(selected ? .isSelected : [])
    }
}
