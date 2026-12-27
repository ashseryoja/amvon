import AppKit
import SwiftUI
import Core
import ProFormat
import Render

extension Store where Item: Identifiable {
    subscript(id id: Item.ID) -> Item? { items.first { $0.id == id } }
    /// Reads and writes one item. After a deletion it keeps showing the last version and writes nothing.
    func binding(_ item: Item) -> Binding<Item> {
        Binding(get: { self[id: item.id] ?? item }, set: { new in if let i = self.items.firstIndex(where: { $0.id == item.id }) { self.items[i] = new } })
    }
    func move(_ id: Item.ID, by d: Int, among: (Item) -> Bool = { _ in true }) {
        guard let from = items.firstIndex(where: { $0.id == id }) else { return }
        let peers = items.indices.filter { among(items[$0]) }
        guard let p = peers.firstIndex(of: from), peers.indices.contains(p + d) else { return }
        items.swapAt(from, peers[p + d])
    }
}
extension ProColor { var ui: Color { Color(cgColor: cg) } }

/// A menu that looks like a field and shows the current choice.
struct Choice<Items: View>: View {
    let label: String, title: String, isEmpty: Bool, items: Items
    init(_ label: String, current: String?, @ViewBuilder items: () -> Items) { self.label = label; title = current ?? "Choose…"; isEmpty = current == nil; self.items = items() }
    var body: some View {
        Menu { items } label: {
            HStack(spacing: DS.Space.s) {
                Text(title).lineLimit(1).truncationMode(.middle).foregroundStyle(isEmpty ? DS.ink3 : DS.ink); Spacer(minLength: 0)
                Image(systemName: "chevron.up.chevron.down").font(DS.caption).foregroundStyle(DS.ink3)
            }.font(DS.body).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
                .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line).allowsHitTesting(false) }.contentShape(.rect)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).accessibilityLabel(label).accessibilityValue(title).help(label)
    }
}
/// A menu item with a tick when it is the current choice.
struct Tick: View {
    let title: String, on: Bool, action: () -> Void
    init(_ title: String, _ on: Bool, action: @escaping () -> Void) { self.title = title; self.on = on; self.action = action }
    var body: some View { Toggle(title, isOn: Binding(get: { on }, set: { _ in action() })) }
}
/// Symbol-only menu, drawn like `IconButton`.
struct IconMenu<Items: View>: View {
    let symbol: String, label: String, items: Items
    @State private var hovering = false
    init(_ symbol: String, _ label: String, @ViewBuilder items: () -> Items) { self.symbol = symbol; self.label = label; self.items = items() }
    var body: some View {
        Menu { items } label: { Image(systemName: symbol).font(DS.title).foregroundStyle(hovering ? DS.ink : DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).background(hovering ? DS.hover : .clear, in: .circle).contentShape(.rect) }
            .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help(label).accessibilityLabel(label).onHover { hovering = $0 }
    }
}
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
/// A switch without a visible name, for rows that already show one.
struct Switch: View {
    let label: String, leads: Bool; @Binding var on: Bool
    /// `leads`: it stands at the beginning of its row, where the style's room for a name would only move it in.
    init(_ label: String, _ on: Binding<Bool>, leads: Bool = false) { self.label = label; self.leads = leads; _on = on }
    var body: some View { Toggle(isOn: $on) { EmptyView() }.toggleStyle(.ds).fixedSize().padding(.leading, leads ? -DS.Space.xl : 0).accessibilityLabel(label).help(label) }
}
/// A number that is taken over when typing ends; anything unreadable goes back to what it was.
struct NumberField: View {
    let label: String; @Binding var value: Double; let range: ClosedRange<Double>, width: Double, decimals: Int
    @State private var typed: String
    @FocusState private var focused: Bool
    init(_ label: String, _ v: Binding<Double>, in range: ClosedRange<Double> = -20000...20000, width: Double = 62, decimals: Int = 0) {
        self.label = label; _value = v; self.range = range; self.width = width; self.decimals = decimals
        _typed = State(initialValue: Self.text(v.wrappedValue, decimals))
    }
    private static func text(_ v: Double, _ d: Int) -> String { v.formatted(.number.precision(.fractionLength(0...d)).grouping(.never).locale(Locale(identifier: "en_US_POSIX"))) }
    private var parsed: Double? { Double(typed.replacingOccurrences(of: ",", with: ".").trimmingCharacters(in: .whitespaces)).flatMap { $0.isFinite ? min(range.upperBound, max(range.lowerBound, $0)) : nil } }
    var body: some View {
        TextField("", text: $typed).multilineTextAlignment(.trailing).monospacedDigit().focused($focused).dsField().frame(width: width)
            .onSubmit(commit).onChange(of: focused) { if !focused { commit() } }.onChange(of: value) { if !focused { typed = Self.text(value, decimals) } }.accessibilityLabel(label).help(label)
    }
    private func commit() { if let v = parsed, v != value { value = v }; typed = Self.text(value, decimals) }
}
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
struct ColorDot: View {
    let label: String; @Binding var color: ProColor
    init(_ label: String, _ c: Binding<ProColor>) { self.label = label; _color = c }
    var body: some View { ColorPicker(label, selection: Binding(get: { color.cg }, set: { if let c = NSColor(cgColor: $0) { color = ProColor(c) } }), supportsOpacity: true).labelsHidden().help(label).accessibilityLabel(label) }
}
struct TransitionFields: View {
    @Binding var transition: Core.Transition
    static func title(_ k: Core.Transition.Kind) -> String {
        switch k { case .cut: "Cut"; case .dissolve: "Dissolve"; case .fadeThroughBlack: "Fade through black"; case .slideLeft: "Slide left"; case .slideRight: "Slide right"; case .slideUp: "Slide up"; case .slideDown: "Slide down"; case .zoom: "Zoom"; case .wipe: "Wipe" }
    }
    var body: some View {
        HStack(spacing: DS.Space.m) {
            Choice("Transition", current: Self.title(transition.kind)) { ForEach(Core.Transition.Kind.allCases, id: \.self) { k in Tick(Self.title(k), k == transition.kind) { transition.kind = k } } }
            if transition.kind != .cut { NumberField("Seconds", $transition.duration, in: 0...10, width: 48, decimals: 1); Text("s").foregroundStyle(DS.ink3) }
        }
    }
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

/// Boxes on a canvas that can be picked, moved and resized with the mouse or the arrow keys. Used for stage layouts and masks.
struct BoxCanvas<ID: Hashable, Picture: View>: View {
    struct Item { var id: ID, name: String, frame: ProRect; /// Drawn on the box while it has nothing to show.
        var note: String? }
    let size: ProSize, items: [Item], picture: Picture
    @Binding var selected: ID?
    let change: (ID, ProRect) -> Void, remove: (ID) -> Void
    @State private var start: ProRect?
    @State private var guides: [Double?] = [nil, nil]
    @FocusState private var focused: Bool
    init(size: ProSize, items: [Item], selected: Binding<ID?>, change: @escaping (ID, ProRect) -> Void, remove: @escaping (ID) -> Void, @ViewBuilder picture: () -> Picture) {
        self.size = size; self.items = items; _selected = selected; self.change = change; self.remove = remove; self.picture = picture()
    }
    var body: some View {
        GeometryReader { g in
            let k = g.size.width / max(size.width, 1)
            ZStack(alignment: .topLeading) {
                picture.allowsHitTesting(false)
                Color.clear.contentShape(.rect).onTapGesture { selected = nil; focused = true }
                ForEach(items, id: \.id) { i in box(i, k) }
                if let x = guides[0] { Rectangle().fill(DS.line3).frame(width: 1).offset(x: x * k).allowsHitTesting(false) }
                if let y = guides[1] { Rectangle().fill(DS.line3).frame(height: 1).offset(y: y * k).allowsHitTesting(false) }
            }
        }.aspectRatio(size.width / max(size.height, 1), contentMode: .fit).clipShape(.rect(cornerRadius: DS.Radius.s, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line2).allowsHitTesting(false) }
            .focusable().focusEffectDisabled().focused($focused)
            .onKeyPress(keys: [.leftArrow, .rightArrow, .upArrow, .downArrow]) { p in
                guard let i = items.first(where: { $0.id == selected }) else { return .ignored }
                let d = p.modifiers.contains(.shift) ? 10.0 : 1; var f = i.frame
                switch p.key { case .leftArrow: f.x -= d; case .rightArrow: f.x += d; case .upArrow: f.y -= d; default: f.y += d }
                change(i.id, f); return .handled
            }
            .onKeyPress(keys: [.delete, .deleteForward]) { _ in guard let s = selected else { return .ignored }; selected = nil; remove(s); return .handled }
            .onKeyPress(.tab) { let l = items; guard !l.isEmpty else { return .ignored }; selected = l[((l.firstIndex { $0.id == selected } ?? -1) + 1) % l.count].id; return .handled }
    }
    @ViewBuilder private func box(_ i: Item, _ k: Double) -> some View {
        let on = i.id == selected, w = max(6, i.frame.width * k), h = max(6, i.frame.height * k)
        ZStack {
            Rectangle().fill(.white.opacity(on ? 0.04 : 0.001))
            Rectangle().strokeBorder(on ? .white : DS.line2, style: StrokeStyle(lineWidth: on ? 1.5 : 1, dash: on ? [] : [3, 3]))
            if let n = i.note { Text(n).font(DS.small).foregroundStyle(on ? DS.ink2 : DS.ink3).lineLimit(1).minimumScaleFactor(0.7).padding(DS.Space.xs) }
        }.frame(width: w, height: h).contentShape(.rect)
            .gesture(DragGesture(minimumDistance: 1, coordinateSpace: .global).onChanged { move(i, $0.translation, k) }.onEnded { _ in start = nil; guides = [nil, nil] })
            .simultaneousGesture(TapGesture().onEnded { selected = i.id; focused = true })
            .overlay { if on { ForEach(0..<8, id: \.self) { n in handle(i, n, k).position(x: [0, 0.5, 1, 1, 1, 0.5, 0, 0][n] * w, y: [0, 0, 0, 0.5, 1, 1, 1, 0.5][n] * h) } } }
            .offset(x: i.frame.x * k, y: i.frame.y * k)
            .accessibilityElement(children: .ignore).accessibilityLabel(i.name).accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton).accessibilityAction { selected = i.id }
    }
    private func handle(_ i: Item, _ n: Int, _ k: Double) -> some View {
        Circle().fill(.white).overlay { Circle().strokeBorder(.black.opacity(0.5), lineWidth: 1) }.frame(width: 10, height: 10).padding(5).contentShape(.rect)
            .gesture(DragGesture(minimumDistance: 1, coordinateSpace: .global).onChanged { v in
                let f = start ?? i.frame; start = f
                change(i.id, BoxMath.resized(f, handle: n, by: CGSize(width: v.translation.width / k, height: v.translation.height / k), in: size, snap: NSEvent.modifierFlags.contains(.command) ? 0 : 6 / k, keepShape: NSEvent.modifierFlags.contains(.shift)))
            }.onEnded { _ in start = nil })
    }
    private func move(_ i: Item, _ t: CGSize, _ k: Double) {
        if selected != i.id { selected = i.id }
        focused = true
        let f = start ?? i.frame; start = f
        let r = BoxMath.moved(f, by: CGSize(width: t.width / k, height: t.height / k), in: size, snap: NSEvent.modifierFlags.contains(.command) ? 0 : 6 / k)
        guides = [r.x, r.y]; change(i.id, r.frame)
    }
}
enum BoxMath {
    /// Moves a box; its edges and middle hold on to the edges and middle of the canvas.
    static func moved(_ f: ProRect, by d: CGSize, in s: ProSize, snap: Double) -> (frame: ProRect, x: Double?, y: Double?) {
        func one(_ p: Double, _ len: Double, _ all: Double) -> (Double, Double?) {
            for (own, line) in [(len / 2, all / 2), (0, 0), (len, all)] where abs(p + own - line) <= snap { return (line - own, line) }
            return (p.rounded(), nil)
        }
        let x = one(f.x + d.width, f.width, s.width), y = one(f.y + d.height, f.height, s.height)
        return (ProRect(x.0, y.0, f.width, f.height), x.1, y.1)
    }
    /// Handles run clockwise from the top left corner.
    static func resized(_ f: ProRect, handle n: Int, by d: CGSize, in s: ProSize, snap: Double, keepShape: Bool = false) -> ProRect {
        var x0 = f.x, y0 = f.y, x1 = f.x + f.width, y1 = f.y + f.height; let least = 10.0
        func stick(_ v: Double, _ all: Double) -> Double { for l in [0, all / 2, all] where abs(v - l) <= snap { return l }; return v.rounded() }
        if [0, 6, 7].contains(n) { x0 = min(stick(x0 + d.width, s.width), x1 - least) }
        if [2, 3, 4].contains(n) { x1 = max(stick(x1 + d.width, s.width), x0 + least) }
        if [0, 1, 2].contains(n) { y0 = min(stick(y0 + d.height, s.height), y1 - least) }
        if [4, 5, 6].contains(n) { y1 = max(stick(y1 + d.height, s.height), y0 + least) }
        if keepShape, f.width > 0, f.height > 0, n % 2 == 0 {
            let k = max((x1 - x0) / f.width, (y1 - y0) / f.height), w = f.width * k, h = f.height * k
            if n == 0 || n == 6 { x0 = x1 - w } else { x1 = x0 + w }
            if n == 0 || n == 2 { y0 = y1 - h } else { y1 = y0 + h }
        }
        return ProRect(x0, y0, x1 - x0, y1 - y0)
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
