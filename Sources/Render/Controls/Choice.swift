import Core
import SwiftUI

/// The visible part of a menu: the current choice and a small arrow. Also for buttons that open a choice of another kind.
public struct ChoiceFace: View {
    /// `field` fills the width it gets and stands in columns of fields; `pill` is as wide as its words and stands in bars; `smallPill` in low bars.
    public enum Look: Sendable { case field, pill, smallPill }
    let title: String, symbol: String?, isEmpty: Bool, isWarning: Bool, look: Look
    public init(_ title: String, symbol: String? = nil, isEmpty: Bool = false, isWarning: Bool = false, look: Look = .field) { self.title = title; self.symbol = symbol; self.isEmpty = isEmpty; self.isWarning = isWarning; self.look = look }
    public var body: some View {
        let ink = isWarning ? DS.warn : isEmpty ? DS.ink3 : DS.ink
        HStack(spacing: DS.Space.s) {
            if let symbol { Image(systemName: symbol).font(DS.caption).foregroundStyle(DS.ink3) }
            if !title.isEmpty { Text(title).lineLimit(1).truncationMode(.middle).foregroundStyle(ink) }
            if look == .field { Spacer(minLength: 0) }
            Image(systemName: look == .field ? "chevron.up.chevron.down" : "chevron.down").font(look == .field ? DS.caption : DS.text(8, .medium)).foregroundStyle(DS.ink3)
        }.font(look == .field ? DS.body : DS.small).padding(.horizontal, look == .field ? DS.Space.m : look == .pill ? DS.Space.l : 10).frame(minHeight: look == .smallPill ? FieldSize.small.height : DS.Height.control)
            .background { if look == .field { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).fill(DS.well) } else { Capsule().fill(DS.raised) } }
            .overlay { if look == .field { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line).allowsHitTesting(false) } }.contentShape(.rect)
    }
}

/// A menu that shows the current choice. Give it a value and its options, or any menu items.
public struct Choice<Items: View>: View {
    let label: String, title: String?, symbol: String?, none: String, look: ChoiceFace.Look, items: Items
    /// `label` is its name for the tooltip and VoiceOver; `current` nil: nothing is chosen yet.
    public init(_ label: String, current: String?, symbol: String? = nil, none: String = "Choose…", look: ChoiceFace.Look = .field, @ViewBuilder items: () -> Items) {
        self.label = label; title = current; self.symbol = symbol; self.none = none; self.look = look; self.items = items()
    }
    public var body: some View {
        Menu { items } label: { ChoiceFace(title ?? none, symbol: symbol, isEmpty: title == nil, look: look) }.quietMenu(label).accessibilityValue(title ?? "")
    }
}
public extension Choice {
    /// `value` nil: the chosen things differ.
    init<Value: Hashable>(_ label: String, _ value: Value?, _ options: [(Value, String)], look: ChoiceFace.Look = .field, set: @escaping (Value) -> Void) where Items == Ticks<Value> {
        self.init(label, current: options.first { $0.0 == value }?.1, none: "–", look: look) { Ticks(value, options, set: set) }
    }
    init<Value: Hashable>(_ label: String, _ value: Binding<Value>, _ options: [(Value, String)], look: ChoiceFace.Look = .field) where Items == Ticks<Value> {
        self.init(label, value.wrappedValue, options, look: look) { value.wrappedValue = $0 }
    }
}
/// Menu items for a list of options, with a tick at the current one.
public struct Ticks<Value: Hashable>: View {
    let value: Value?, options: [(Value, String)], set: (Value) -> Void
    public init(_ value: Value?, _ options: [(Value, String)], set: @escaping (Value) -> Void) { self.value = value; self.options = options; self.set = set }
    public var body: some View { ForEach(options.indices, id: \.self) { i in Tick(options[i].1, options[i].0 == value) { set(options[i].0) } } }
}
/// A menu item with a tick when it is the current choice.
public struct Tick: View {
    let title: String, on: Bool, action: () -> Void
    public init(_ title: String, _ on: Bool, action: @escaping () -> Void) { self.title = title; self.on = on; self.action = action }
    public var body: some View { Toggle(title, isOn: Binding(get: { on }, set: { _ in action() })) }
}

/// A menu behind a symbol, drawn like `IconButton`: “ellipsis” for rare actions, “plus” for several ways to add.
public struct IconMenu<Items: View>: View {
    let symbol: String, label: String, size: Double, items: Items
    @State private var isHovered = false
    @Environment(\.isEnabled) private var isEnabled
    public init(_ symbol: String, _ label: String, size: Double = DS.Height.control, @ViewBuilder items: () -> Items) { self.symbol = symbol; self.label = label; self.size = size; self.items = items() }
    public var body: some View {
        Menu { items } label: {
            Image(systemName: symbol).font(.system(size: size * 0.45, weight: .regular)).foregroundStyle(isHovered ? DS.ink : DS.ink2).frame(width: size, height: size)
                .background(isHovered ? DS.pressed : .clear, in: .circle).contentShape(.circle)
        }.quietMenu(label).fixedSize().opacity(isEnabled ? 1 : 0.35).onHover { isHovered = $0 }.animation(DS.Motion.quick, value: isHovered)
    }
}
public extension View {
    /// A menu that is only its label, with a name for the tooltip and VoiceOver.
    func quietMenu(_ label: String) -> some View { menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).help(label).accessibilityLabel(label) }
}

/// A switch without a visible name, for rows that already show one.
public struct Switch: View {
    let label: String; @Binding var isOn: Bool
    public init(_ label: String, _ isOn: Binding<Bool>) { self.label = label; _isOn = isOn }
    public var body: some View {
        Button { withAnimation(DS.Motion.base) { isOn.toggle() } } label: { SwitchFace(isOn: isOn).frame(minHeight: DS.Height.chip).contentShape(.rect) }.buttonStyle(.plain).help(label)
            .accessibilityRepresentation { Toggle(label, isOn: $isOn) }
    }
}
struct SwitchFace: View {
    let isOn: Bool
    @Environment(\.isEnabled) private var isEnabled
    var body: some View {
        Capsule().fill(isOn ? .white : DS.raised).overlay { Capsule(style: .circular).strokeBorder(isOn ? .clear : DS.line2) }.frame(width: 30, height: 18)
            .overlay(alignment: isOn ? .trailing : .leading) { Circle().fill(isOn ? .black : DS.ink3).padding(3) }.opacity(isEnabled ? 1 : 0.35)
    }
}

/// How something changes into the next: the kind and how long it takes. Used for slides, media, props, objects and Looks alike.
public struct TransitionFields: View {
    /// Seconds a transition may take.
    public static let lengths = 0.1...60.0
    let transition: Core.Transition, label: String, symbol: String?, inherited: String?, inherits: Bool, look: ChoiceFace.Look, set: (Core.Transition?) -> Void
    /// `inherited`: the name of the choice “as set elsewhere”, which sets nil; `inherits`: that is the current choice.
    public init(_ transition: Core.Transition, label: String = "Transition", symbol: String? = nil, inherited: String? = nil, inherits: Bool = false, look: ChoiceFace.Look = .field, set: @escaping (Core.Transition?) -> Void) {
        self.transition = transition; self.label = label; self.symbol = symbol; self.inherited = inherited; self.inherits = inherits; self.look = look; self.set = set
    }
    public init(_ transition: Binding<Core.Transition>, label: String = "Transition", symbol: String? = nil, look: ChoiceFace.Look = .field) { self.init(transition.wrappedValue, label: label, symbol: symbol, look: look) { if let t = $0 { transition.wrappedValue = t } } }
    public var body: some View {
        HStack(spacing: DS.Space.s) {
            Choice(label, current: inherits ? inherited ?? "" : transition.kind.title, symbol: symbol, look: look) {
                if let inherited { Tick(inherited, inherits) { set(nil) }; Divider() }
                ForEach(Core.Transition.Kind.allCases, id: \.self) { k in Tick(k.title, !inherits && k == transition.kind) { set(Core.Transition(k, duration: transition.duration > 0 ? transition.duration : 0.5)) } }
            }
            if !inherits, transition.kind != .cut {
                NumberField("\(label): how long", transition.duration, in: Self.lengths, step: 0.5, digits: 2, unit: "s", width: look == .smallPill ? 62 : 72, size: look == .smallPill ? .small : .regular) { set(Core.Transition(transition.kind, duration: $0)) }
            }
        }
    }
}
public extension Core.Transition.Kind {
    var title: String {
        switch self { case .cut: "Cut"; case .dissolve: "Dissolve"; case .fadeThroughBlack: "Through black"; case .slideLeft: "Push left"; case .slideRight: "Push right"; case .slideUp: "Push up"; case .slideDown: "Push down"; case .zoom: "Zoom"; case .wipe: "Wipe" }
    }
}
