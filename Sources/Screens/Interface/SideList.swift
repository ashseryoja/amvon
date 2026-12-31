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
                        ItemRows(list, duplicate: duplicate, delete: delete, extra: extra) { i in SideRow(i.name, selected: i.id == selected) { choose(i.id); keys.take() } trailing: { trailing(i) } }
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
struct SideRow<Trailing: View>: View {
    let title: String, selected: Bool, action: () -> Void, trailing: Trailing
    init(_ title: String, selected: Bool, action: @escaping () -> Void, @ViewBuilder trailing: () -> Trailing = { EmptyView() }) { self.title = title; self.selected = selected; self.action = action; self.trailing = trailing() }
    var body: some View {
        Button(action: action) { HStack(spacing: DS.Space.m) { Text(title).lineLimit(1); Spacer(minLength: 0); trailing }.dsRow(selected: selected) }.buttonStyle(.plain).help(title).accessibilityAddTraits(selected ? .isSelected : [])
    }
}
