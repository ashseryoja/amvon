import AppKit
import SwiftUI
import Core
import ProFormat
import Render


/// Takes the cursor a window would otherwise put into its first name field, where a stray key would rename a screen.
struct QuietStart: NSViewRepresentable {
    final class Holder: NSView {
        override var acceptsFirstResponder: Bool { true }
        override func viewDidMoveToWindow() { window?.initialFirstResponder = self; DispatchQueue.main.async { [weak self] in if let self, let w = self.window, w.firstResponder is NSText { w.makeFirstResponder(self) } } }
    }
    func makeNSView(context: Context) -> Holder { Holder() }
    func updateNSView(_ v: Holder, context: Context) {}
}
/// The sign between width and height.
struct Times: View { var body: some View { Image(systemName: "multiply").font(DS.caption).foregroundStyle(DS.ink3).accessibilityHidden(true) } }
/// A name that is taken over when typing ends; an empty one is refused unless it means something.
struct NameField: View {
    let label: String, name: String, allowsEmpty: Bool, rename: (String) -> Void
    @State private var typed: String
    @FocusState private var focused: Bool
    init(_ label: String, _ name: String, allowsEmpty: Bool = false, rename: @escaping (String) -> Void) { self.label = label; self.name = name; self.allowsEmpty = allowsEmpty; self.rename = rename; _typed = State(initialValue: name) }
    var body: some View {
        TextField(label, text: $typed).focused($focused).dsField().onSubmit(commit).onChange(of: focused) { if !focused { commit() } }.onChange(of: name) { typed = name }.accessibilityLabel(label)
    }
    private func commit() { let n = typed.trimmingCharacters(in: .whitespacesAndNewlines); if n.isEmpty, !allowsEmpty { typed = name } else if n != name { rename(n) } }
}
/// One line of advice: a quiet symbol and what to do about it.
struct Notice<Actions: View>: View {
    let symbol: String, text: String, color: Color, actions: Actions
    init(_ text: String, symbol: String = "exclamationmark.triangle", color: Color = DS.warn, @ViewBuilder actions: () -> Actions = { EmptyView() }) { self.text = text; self.symbol = symbol; self.color = color; self.actions = actions() }
    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: DS.Space.m) {
            Image(systemName: symbol).font(DS.small).foregroundStyle(color)
            Text(text).font(DS.small).foregroundStyle(DS.ink2).fixedSize(horizontal: false, vertical: true); Spacer(minLength: DS.Space.m); actions
        }.frame(minHeight: 24).accessibilityElement(children: .combine)
    }
}
/// The list beside an editor.
struct SideList<Rows: View, Add: View>: View {
    let title: String, add: Add, rows: Rows
    init(_ title: String, @ViewBuilder add: () -> Add, @ViewBuilder rows: () -> Rows) { self.title = title; self.add = add(); self.rows = rows() }
    var body: some View {
        VStack(spacing: 0) { PanelHeader(title) { add }; ScrollView { LazyVStack(alignment: .leading, spacing: 2) { rows }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m) } }.frame(width: 226)
    }
}
struct SideRow<Trailing: View>: View {
    let title: String, selected: Bool, action: () -> Void, trailing: Trailing
    init(_ title: String, selected: Bool, action: @escaping () -> Void, @ViewBuilder trailing: () -> Trailing = { EmptyView() }) { self.title = title; self.selected = selected; self.action = action; self.trailing = trailing() }
    var body: some View {
        Button(action: action) { HStack(spacing: DS.Space.m) { Text(title).lineLimit(1); Spacer(minLength: 0); trailing }.dsRow(selected: selected) }.buttonStyle(.plain).accessibilityAddTraits(selected ? .isSelected : [])
    }
}

/// Position and size of a box as numbers.
struct PlaceFields: View {
    @Binding var frame: ProRect
    var body: some View {
        Grid(horizontalSpacing: DS.Space.m, verticalSpacing: DS.Space.s) {
            GridRow { one("X", "Left", \.x); one("Y", "Top", \.y) }
            GridRow { one("W", "Width", \.width, 1); one("H", "Height", \.height, 1) }
        }
    }
    private func one(_ t: String, _ name: String, _ k: WritableKeyPath<ProRect, Double>, _ least: Double = -20000) -> some View {
        HStack(spacing: DS.Space.s) { Text(t).font(DS.caption).foregroundStyle(DS.ink3).frame(width: 12); NumberField(name, Binding(get: { frame[keyPath: k] }, set: { frame[keyPath: k] = $0 }), in: least...20000, width: 78) }
    }
}
