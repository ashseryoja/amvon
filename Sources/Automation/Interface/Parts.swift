import SwiftUI
import Core
import Render

/// The visible part of a menu or picker: the current choice and a small arrow.
struct ChoiceFace: View {
    let title: String; var symbol: String?; var isEmpty = false
    var body: some View {
        HStack(spacing: DS.Space.s) {
            if let symbol { Image(systemName: symbol).font(DS.caption).foregroundStyle(DS.ink3) }
            Text(title).lineLimit(1).truncationMode(.middle).foregroundStyle(isEmpty ? DS.ink3 : DS.ink)
            Image(systemName: "chevron.down").font(DS.caption).imageScale(.small).foregroundStyle(DS.ink3)
        }.font(DS.small).padding(.horizontal, DS.Space.l).frame(minHeight: DS.Height.control).background(DS.raised, in: .capsule).contentShape(.capsule)
    }
}
struct Choice<Value: Hashable>: View {
    let label: String; @Binding var value: Value; let items: [(Value, String)]
    init(_ label: String, _ value: Binding<Value>, _ items: [(Value, String)]) { self.label = label; _value = value; self.items = items }
    var body: some View {
        let current = items.first { $0.0 == value }?.1
        Menu {
            ForEach(items.indices, id: \.self) { i in Toggle(items[i].1, isOn: Binding(get: { items[i].0 == value }, set: { _ in value = items[i].0 })) }
        } label: { ChoiceFace(title: current ?? "Choose…", isEmpty: current == nil) }
            .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help(label).accessibilityLabel(label).accessibilityValue(current ?? "")
    }
}
/// Rare actions of a row or panel, drawn like `IconButton`.
struct MoreMenu<Items: View>: View {
    let label: String, items: Items
    init(_ label: String, @ViewBuilder items: () -> Items) { self.label = label; self.items = items() }
    var body: some View {
        Menu { items } label: { Image(systemName: "ellipsis").font(DS.title).foregroundStyle(DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).contentShape(.rect) }
            .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help(label).accessibilityLabel(label)
    }
}
/// A switch without a visible name, for rows that already show one.
struct Switch: View {
    let label: String; @Binding var on: Bool
    init(_ label: String, _ on: Binding<Bool>) { self.label = label; _on = on }
    var body: some View { Toggle(isOn: $on) { EmptyView() }.toggleStyle(.ds).fixedSize().padding(.leading, -2 * DS.Space.m).accessibilityLabel(label).help(label) }
}
/// A whole number: type it, or hold minus and plus.
struct NumberBox: View {
    let label: String; @Binding var value: Int; let range: ClosedRange<Int>; var offset = 0
    @State private var text = ""
    @FocusState private var focused: Bool
    var body: some View {
        HStack(spacing: 0) {
            IconButton("minus", "Lower \(label.lowercased())", size: 24) { value = max(range.lowerBound, value - 1) }.disabled(value <= range.lowerBound)
            TextField(label, text: $text).textFieldStyle(.plain).font(DS.small).monospacedDigit().multilineTextAlignment(.center).frame(width: 30).focused($focused).accessibilityLabel(label)
                .onAppear { show() }.onChange(of: value) { show() }.onChange(of: offset) { show() }.onSubmit(apply).onChange(of: focused) { if !focused { apply() } }
            IconButton("plus", "Raise \(label.lowercased())", size: 24) { value = min(range.upperBound, value + 1) }.disabled(value >= range.upperBound)
        }.buttonRepeatBehavior(.enabled).padding(.horizontal, 3).frame(minHeight: DS.Height.control).background(DS.raised, in: .capsule).help(label)
    }
    private func show() { text = String(value + offset) }
    private func apply() { if let n = Int(text), range.contains(n - offset) { value = n - offset }; show() }
}
/// A number field that applies when editing ends, so half-typed ports do nothing.
struct PortField: View {
    @Binding var port: UInt16
    @State private var text = ""
    @FocusState private var focused: Bool
    var body: some View {
        TextField("Port", text: $text).monospacedDigit().multilineTextAlignment(.trailing).focused($focused).frame(width: 60).dsField().accessibilityLabel("Port").help("A number from 1024 to 65535")
            .onAppear { text = String(port) }.onChange(of: port) { text = String(port) }.onSubmit(apply).onChange(of: focused) { if !focused { apply() } }
    }
    private func apply() { if let p = UInt16(text), p >= 1024 { if p != port { port = p } } else { text = String(port) } }
}

/// What something is doing right now, in one line.
struct StateLine: View {
    enum Tone { case off, busy, good, problem }
    let text: String, tone: Tone
    init(_ text: String, _ tone: Tone) { self.text = text; self.tone = tone }
    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: DS.Space.m) {
            Circle().fill(tone == .good ? DS.good : tone == .problem ? DS.bad : tone == .busy ? DS.warn : DS.ink4).frame(width: 7, height: 7).alignmentGuide(.firstTextBaseline) { $0[.bottom] + 1 }
            Text(text).font(DS.small).foregroundStyle(tone == .problem ? DS.bad : DS.ink2).fixedSize(horizontal: false, vertical: true)
        }
    }
}
/// Quiet second line under a setting.
struct Hint: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View { Text(text).font(DS.caption).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true) }
}
/// Settings that belong together: a caption and space, no box.
struct Block<C: View>: View {
    let title: String, content: C
    init(_ title: String, @ViewBuilder content: () -> C) { self.title = title; self.content = content() }
    var body: some View { VStack(alignment: .leading, spacing: DS.Space.s) { SectionLabel(title); content }.frame(maxWidth: .infinity, alignment: .leading).padding(.bottom, DS.Space.m) }
}
struct CopyButton: View {
    let text: String, what: String
    var body: some View { IconButton("doc.on.doc", "Copy \(what)", size: 26) { NSPasteboard.general.clearContents(); NSPasteboard.general.setString(text, forType: .string) } }
}

/// Placeholder of a field, weaker than anything typed.
func placeholder(_ s: String) -> Text { Text(s).foregroundStyle(DS.ink4) }

extension View {
    /// Arrow keys move through a list, Delete removes what is chosen.
    func listKeys(step: @escaping (Int) -> Void, delete: @escaping () -> Void) -> some View { modifier(ListKeys(step: step, delete: delete)) }
    /// Fonts and ink for content shown outside a window's panel, such as popovers.
    func dsText() -> some View { font(DS.body).foregroundStyle(DS.ink).tint(.white).toggleStyle(.ds) }
}
private struct ListKeys: ViewModifier {
    let step: (Int) -> Void, delete: () -> Void
    @FocusState private var focused: Bool
    func body(content: Content) -> some View {
        content.focusable().focusEffectDisabled().focused($focused).simultaneousGesture(TapGesture().onEnded { focused = true })
            .onKeyPress(.upArrow) { step(-1); return .handled }.onKeyPress(.downArrow) { step(1); return .handled }
            .onDeleteCommand(perform: delete)
    }
}
