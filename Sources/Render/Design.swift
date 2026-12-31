import SwiftUI
import CoreText

// The app's visual language: black ground, quiet floating panels, hairlines instead of fills, white for the main action.
// Rules and examples: docs/DESIGN.md. Use these names everywhere; no literal colours, radii or font sizes in features.

public enum DS {
    // Ground and surfaces
    public static let bg = Color.black, panel = Color(white: 0.045), popup = Color(white: 0.09), raised = Color.white.opacity(0.07), card = Color.white.opacity(0.035), well = Color.white.opacity(0.03)
    public static let hover = Color.white.opacity(0.06), pressed = Color.white.opacity(0.10), selected = Color.white.opacity(0.10)
    // Hairlines
    public static let line = Color.white.opacity(0.08), line2 = Color.white.opacity(0.16), line3 = Color.white.opacity(0.40)
    /// Edge of glass: lit from above.
    public static let edge = LinearGradient(stops: [.init(color: .white.opacity(0.18), location: 0), .init(color: .white.opacity(0.06), location: 0.35), .init(color: .white.opacity(0.03), location: 0.7), .init(color: .white.opacity(0.08), location: 1)], startPoint: .top, endPoint: .bottom)
    public static let sheen = LinearGradient(colors: [.white.opacity(0.045), .white.opacity(0.008), .clear], startPoint: .top, endPoint: .bottom)
    // Ink is white at different strengths: main, text, secondary, hint, disabled. Hierarchy comes from strength, not from bold.
    public static let ink = Color.white, ink2 = Color.white.opacity(0.80), ink3 = Color.white.opacity(0.58), ink4 = Color.white.opacity(0.34)
    // Colour has meaning. `live` is reserved for what the audience sees right now.
    public static let live = Color(red: 0.93, green: 0.13, blue: 0.13), good = Color(red: 0.443, green: 0.816, blue: 0.514), warn = Color(red: 0.91, green: 0.698, blue: 0.353), bad = Color(red: 1, green: 0.478, blue: 0.51)

    public enum Space { public static let xs = 4.0, s = 6.0, m = 8.0, l = 12.0, xl = 16.0, xxl = 24.0 }
    public enum Radius { public static let s = 8.0, m = 10.0, l = 18.0, xl = 22.0 }
    public enum Height { public static let chip = 22.0, control = 30.0, row = 32.0 }
    public enum Motion { public static let quick = Animation.easeOut(duration: 0.15), base = Animation.timingCurve(0.22, 1, 0.36, 1, duration: 0.28) }

    /// Unbounded, for names of places: windows, panels, empty states. Never for controls.
    public static func display(_ size: Double = 20) -> Font { Font(DSFonts.display(size)) }
    /// How wide a heading is, to choose a layout without trying several.
    @MainActor public static func displayWidth(_ text: String, _ size: Double = 13) -> Double {
        if let known = widths["\(size) \(text)"] { return known }
        let w = (text as NSString).size(withAttributes: [.font: DSFonts.display(size)]).width
        if widths.count > 200 { widths = [:] }
        widths["\(size) \(text)"] = w; return w
    }
    @MainActor private static var widths: [String: Double] = [:]
    /// The font file behind `display`, for pages that are drawn elsewhere, such as the web remote.
    public static var displayFontFile: URL { DSFonts.resources.appendingPathComponent("Unbounded.ttf") }
    /// Interface text: Garet when it is installed on this Mac, otherwise the system font slightly widened.
    public static func text(_ size: Double = 13, _ weight: Font.Weight = .regular) -> Font {
        DSFonts.hasGaret ? .custom("Garet-Book", fixedSize: size) : .system(size: size, weight: weight).width(Font.Width(0.09))
    }
    public static let title = text(14, .medium), body = text(13), strong = text(13, .medium), small = text(12), caption = text(11), mono = Font.system(size: 12, design: .monospaced)
    /// Clock faces and counters: digits keep their width.
    public static func digits(_ size: Double) -> Font { .system(size: size, weight: .light).width(Font.Width(0.09)).monospacedDigit() }
}
enum DSFonts {
    static let hasGaret = NSFont(name: "Garet-Book", size: 13) != nil
    /// Resources sit in the app's Resources folder when packaged, and in the build folder otherwise.
    static let resources: URL = {
        let packaged = Bundle.main.resourceURL?.appendingPathComponent("Amvon_Render.bundle")
        let b = packaged.flatMap(Bundle.init(url:)) ?? Bundle.module
        return b.url(forResource: "Resources", withExtension: nil) ?? b.bundleURL
    }()
    /// Read straight from the file: works without installing or registering the font.
    private static let unbounded: CTFontDescriptor? = (CTFontManagerCreateFontDescriptorsFromURL(resources.appendingPathComponent("Unbounded.ttf") as CFURL) as? [CTFontDescriptor])?.first
    /// The font of `DS.text` for AppKit fields.
    static func words(_ size: Double) -> NSFont { NSFont(name: "Garet-Book", size: size) ?? .systemFont(ofSize: size, weight: .regular, width: .init(rawValue: 0.09)) }
    /// The same with digits of one width.
    static func digits(_ size: Double) -> NSFont {
        let f = words(size)
        let d = f.fontDescriptor.addingAttributes([.featureSettings: [[NSFontDescriptor.FeatureKey.typeIdentifier: kNumberSpacingType, .selectorIdentifier: kMonospacedNumbersSelector]]])
        return NSFont(descriptor: d, size: size) ?? f
    }
    static func display(_ size: Double) -> NSFont {
        guard let unbounded else { return .systemFont(ofSize: size, weight: .semibold) }
        let medium = CTFontDescriptorCreateCopyWithVariation(unbounded, 0x77676874 as CFNumber, 500)
        return CTFontCreateWithFontDescriptor(medium, size, nil) as NSFont
    }
}

// MARK: Surfaces
public extension View {
    /// A floating panel: the only container with its own background.
    func dsPanel(radius: Double = DS.Radius.l) -> some View {
        background { ZStack { DS.panel; DS.sheen } }.clipShape(.rect(cornerRadius: radius, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: radius, style: .continuous).strokeBorder(DS.edge).allowsHitTesting(false) }
    }
    /// Something small that floats over the rest, such as a message.
    func dsFloat(radius: Double = DS.Radius.l) -> some View {
        background(DS.popup, in: .rect(cornerRadius: radius, style: .continuous)).overlay { RoundedRectangle(cornerRadius: radius, style: .continuous).strokeBorder(DS.line2).allowsHitTesting(false) }.shadow(color: .black.opacity(0.5), radius: 16, y: 6)
    }
    /// A card inside a panel, for example a slide or a timer.
    func dsCard(selected: Bool = false, live: Bool = false, radius: Double = DS.Radius.m) -> some View {
        background(DS.card).clipShape(.rect(cornerRadius: radius, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: radius, style: .continuous).strokeBorder(live ? DS.live : selected ? .white : DS.line, lineWidth: live || selected ? 2 : 1).allowsHitTesting(false) }
    }
    /// A list row: hover and selection, nothing else.
    func dsRow(selected: Bool = false) -> some View { modifier(RowStyle(selected: selected)) }
    /// A text field or editor.
    func dsField() -> some View { modifier(FieldStyle()) }
}
private struct RowStyle: ViewModifier {
    let selected: Bool
    @State private var hovering = false
    func body(content: Content) -> some View {
        content.font(DS.body).foregroundStyle(selected ? DS.ink : DS.ink2).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.row)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(selected ? DS.selected : hovering ? DS.hover : .clear, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .contentShape(.rect).onHover { hovering = $0 }.animation(DS.Motion.quick, value: hovering)
    }
}
private struct FieldStyle: ViewModifier {
    @FocusState private var focused: Bool
    func body(content: Content) -> some View {
        content.textFieldStyle(.plain).font(DS.body).foregroundStyle(DS.ink).focused($focused).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control)
            .background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(focused ? DS.line3 : DS.line).allowsHitTesting(false) }
    }
}
public struct Hairline: View {
    let vertical: Bool
    public init(vertical: Bool = false) { self.vertical = vertical }
    public var body: some View { DS.line.frame(width: vertical ? 1 : nil, height: vertical ? nil : 1) }
}

// MARK: Buttons
public struct DSButtonStyle: ButtonStyle {
    /// primary: one per view, white. plain: everything else. outline: beside a primary. danger: destructive. live: puts something on air.
    public enum Kind: Sendable { case primary, plain, outline, danger, live }
    let kind: Kind
    public init(_ kind: Kind) { self.kind = kind }
    public func makeBody(configuration c: Configuration) -> some View { Face(kind: kind, c: c) }
    private struct Face: View {
        let kind: Kind; let c: Configuration
        @State private var hovering = false
        @Environment(\.isEnabled) private var enabled
        var body: some View {
            let shape = Capsule(style: .circular)
            c.label.font(DS.strong).lineLimit(1).padding(.horizontal, 14).frame(minWidth: DS.Height.control, minHeight: DS.Height.control)
                .foregroundStyle(kind == .primary ? .black : kind == .danger ? DS.bad : kind == .live ? .white : DS.ink)
                .background { switch kind {
                    case .primary: shape.fill(.white.opacity(c.isPressed ? 0.75 : hovering ? 0.9 : 1))
                    case .live: shape.fill(DS.live.opacity(c.isPressed ? 0.75 : hovering ? 0.9 : 1))
                    default: shape.fill(c.isPressed ? DS.pressed : hovering ? DS.hover : .clear)
                } }
                .overlay { if kind == .outline { shape.strokeBorder(DS.line2) } }
                .opacity(enabled ? 1 : 0.35).contentShape(.rect).onHover { hovering = $0 }.animation(DS.Motion.quick, value: hovering)
        }
    }
}
public extension ButtonStyle where Self == DSButtonStyle { static func ds(_ kind: DSButtonStyle.Kind = .plain) -> DSButtonStyle { DSButtonStyle(kind) } }

/// A symbol-only button. The label is required: it is the tooltip and the VoiceOver name.
public struct IconButton: View {
    let symbol: String, label: String, active: Bool, tint: Color?, size: Double, action: () -> Void
    @State private var hovering = false
    @Environment(\.isEnabled) private var enabled
    public init(_ symbol: String, _ label: String, active: Bool = false, tint: Color? = nil, size: Double = DS.Height.control, action: @escaping () -> Void) {
        self.symbol = symbol; self.label = label; self.active = active; self.tint = tint; self.size = size; self.action = action
    }
    public var body: some View {
        Button(action: action) {
            Image(systemName: symbol).font(.system(size: size * 0.45, weight: .regular)).foregroundStyle(active ? .black : tint ?? (hovering ? DS.ink : DS.ink2))
                .frame(width: size, height: size).background(active ? .white : hovering ? DS.pressed : .clear, in: .circle).contentShape(.circle)
        }.buttonStyle(.plain).help(label).accessibilityLabel(label).accessibilityAddTraits(active ? .isSelected : []).opacity(enabled ? 1 : 0.35).onHover { hovering = $0 }.animation(DS.Motion.quick, value: hovering)
    }
}

// MARK: Choices
/// A segmented choice: the current one is a white pill.
public struct Segments<Value: Hashable>: View {
    public struct Item { let value: Value, title: String, symbol: String?
        public init(_ value: Value, _ title: String, symbol: String? = nil) { self.value = value; self.title = title; self.symbol = symbol } }
    let items: [Item], iconsOnly: Bool, inset: Double
    @Binding var selection: Value
    @Namespace private var space
    /// `inset`: the room on both sides of a name or icon; less of it where two of these share a narrow row.
    public init(_ selection: Binding<Value>, _ items: [Item], iconsOnly: Bool = false, inset: Double = 10) { _selection = selection; self.items = items; self.iconsOnly = iconsOnly; self.inset = inset }
    public var body: some View {
        HStack(spacing: 2) {
            ForEach(items, id: \.value) { i in
                let on = selection == i.value
                Button { withAnimation(DS.Motion.base) { selection = i.value } } label: {
                    HStack(spacing: 5) { if let s = i.symbol { Image(systemName: s).font(.system(size: 11, weight: .medium)) }; if !iconsOnly || i.symbol == nil { Text(i.title).font(DS.small.weight(.medium)).lineLimit(1) } }
                        .foregroundStyle(on ? .black : DS.ink2).padding(.horizontal, inset).frame(minHeight: 24)
                        .background { if on { Capsule().fill(.white).matchedGeometryEffect(id: "pill", in: space) } }.contentShape(.rect)
                }.buttonStyle(.plain).help(i.title).accessibilityLabel(i.title).accessibilityAddTraits(on ? .isSelected : [])
            }
        }.padding(3).background(DS.raised, in: .capsule)
    }
}
/// A small switch: white when on.
public struct DSToggleStyle: ToggleStyle {
    public init() {}
    public func makeBody(configuration c: Configuration) -> some View {
        Button { withAnimation(DS.Motion.base) { c.isOn.toggle() } } label: {
            HStack(spacing: DS.Space.m) {
                c.label.font(DS.body).foregroundStyle(DS.ink)
                Spacer(minLength: DS.Space.m)
                SwitchFace(isOn: c.isOn)
            }.contentShape(.rect)
        }.buttonStyle(.plain).accessibilityRepresentation { Toggle(isOn: c.$isOn) { c.label } }
    }
}
public extension ToggleStyle where Self == DSToggleStyle { static var ds: DSToggleStyle { DSToggleStyle() } }

/// A thin slider without ticks. Keyboard and VoiceOver work through `accessibilityAdjustableAction`.
public struct SlimSlider: View {
    @Binding var value: Double
    let range: ClosedRange<Double>, label: String
    @State private var active = false
    public init(_ label: String, value: Binding<Double>, in range: ClosedRange<Double> = 0...1) { self.label = label; _value = value; self.range = range }
    public var body: some View {
        GeometryReader { g in
            let span = max(range.upperBound - range.lowerBound, .ulpOfOne), t = min(1, max(0, (value - range.lowerBound) / span)), w = max(g.size.width - 12, 1)
            ZStack(alignment: .leading) {
                Capsule().fill(DS.line2).frame(height: 3); Capsule().fill(.white).frame(width: 6 + w * t, height: 3)
                Circle().fill(.white).frame(width: 12, height: 12).scaleEffect(active ? 1.2 : 1).offset(x: w * t)
            }.frame(maxHeight: .infinity).contentShape(.rect)
                .gesture(DragGesture(minimumDistance: 0).onChanged { active = true; value = range.lowerBound + min(1, max(0, ($0.location.x - 6) / w)) * span }.onEnded { _ in active = false })
        }.frame(height: 18).animation(DS.Motion.quick, value: active).accessibilityElement().accessibilityLabel(label).accessibilityValue(value.formatted(.number.precision(.fractionLength(0...2))))
            .accessibilityAdjustableAction { let step = (range.upperBound - range.lowerBound) / 20; value = min(range.upperBound, max(range.lowerBound, value + ($0 == .increment ? step : -step))) }
    }
}

// MARK: Small parts
/// Heading of a panel: serif title, optional count, actions on the right.
public struct PanelHeader<Actions: View>: View {
    let title: String, detail: String?, actions: Actions
    public init(_ title: String, detail: String? = nil, @ViewBuilder actions: () -> Actions = { EmptyView() }) { self.title = title; self.detail = detail; self.actions = actions() }
    public var body: some View {
        HStack(spacing: DS.Space.s) {
            Text(title).font(DS.display(13)).tracking(-0.2).foregroundStyle(DS.ink).accessibilityAddTraits(.isHeader)
            if let detail { Text(detail).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit() }
            Spacer(minLength: DS.Space.m); actions
        }.lineLimit(1).padding(.leading, DS.Space.xl).padding(.trailing, DS.Space.l).frame(height: 44)
    }
}
/// Quiet caption above a group of controls.
public struct SectionLabel: View {
    let text: String
    public init(_ text: String) { self.text = text }
    public var body: some View { Text(text).font(DS.caption).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, alignment: .leading).accessibilityAddTraits(.isHeader) }
}
/// A setting or property: name on the left, control on the right.
public struct Field<Control: View>: View {
    let title: String, control: Control
    public init(_ title: String, @ViewBuilder control: () -> Control) { self.title = title; self.control = control() }
    public var body: some View { HStack(spacing: DS.Space.l) { Text(title).font(DS.body).foregroundStyle(DS.ink2); Spacer(minLength: DS.Space.m); control }.frame(minHeight: DS.Height.control) }
}
public struct Chip: View {
    let text: String, color: Color?
    public init(_ text: String, color: Color? = nil) { self.text = text; self.color = color }
    public var body: some View {
        HStack(spacing: 5) { if let color { Circle().fill(color).frame(width: 6, height: 6) }; Text(text).font(DS.caption).foregroundStyle(DS.ink2).lineLimit(1) }
            .padding(.horizontal, DS.Space.m).frame(height: DS.Height.chip).background(DS.raised, in: .capsule)
    }
}
/// What to show when there is nothing yet: say what goes here and offer the first step.
public struct EmptyState<Actions: View>: View {
    let symbol: String, title: String, hint: String, actions: Actions
    public init(_ symbol: String, _ title: String, hint: String, @ViewBuilder actions: () -> Actions = { EmptyView() }) { self.symbol = symbol; self.title = title; self.hint = hint; self.actions = actions() }
    /// The room there is, and what the words and buttons need.
    @State private var room = Double.infinity
    @State private var need = 0.0
    private static var symbolHeight: Double { 28 }
    public var body: some View {
        VStack(spacing: DS.Space.m) {
            // In a low panel the words come first.
            if room >= need + Self.symbolHeight + DS.Space.m + 2 * DS.Space.s { Image(systemName: symbol).font(.system(size: 22, weight: .light)).foregroundStyle(DS.ink3).frame(height: Self.symbolHeight) }
            VStack(spacing: DS.Space.m) {
                Text(title).font(DS.display(15)).tracking(-0.2).foregroundStyle(DS.ink)
                EvenLines(width: 280) { Text(hint).font(DS.small).foregroundStyle(DS.ink3).multilineTextAlignment(.center) }
                HStack(spacing: DS.Space.m) { actions }.padding(.top, DS.Space.xs)
            }.onGeometryChange(for: Double.self) { $0.size.height } action: { need = $0 }
        }.padding(.horizontal, DS.Space.xl).padding(.vertical, DS.Space.s).frame(maxWidth: .infinity, minHeight: 0, maxHeight: .infinity).onGeometryChange(for: Double.self) { $0.size.height } action: { room = $0 }
    }
}
/// Breaks a text into lines of about the same length, at most `width`, so that no word is left alone on the last one. It is never cut off.
struct EvenLines: Layout {
    let width: Double
    func sizeThatFits(proposal p: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        guard let t = subviews.first else { return .zero }
        let most = min(p.width ?? width, width), whole = t.sizeThatFits(ProposedViewSize(width: most, height: nil))
        var low = most / 2, high = most
        for _ in 0..<6 where high - low > 4 { let w = (low + high) / 2; if t.sizeThatFits(ProposedViewSize(width: w, height: nil)).height > whole.height + 1 { low = w } else { high = w } }
        return CGSize(width: high.rounded(.up), height: whole.height)
    }
    func placeSubviews(in b: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        subviews.first?.place(at: CGPoint(x: b.midX, y: b.minY), anchor: .top, proposal: ProposedViewSize(width: b.width, height: nil))
    }
}
/// The gap between two panels, which can be dragged to resize one of them.
public struct ResizeGap: View {
    @Binding var size: Double
    let range: ClosedRange<Double>, vertical: Bool, inverted: Bool
    @State private var start: Double?
    @State private var hovering = false
    /// `inverted`: the panel being sized is after the gap.
    public init(_ size: Binding<Double>, in range: ClosedRange<Double>, vertical: Bool = true, inverted: Bool = false) { _size = size; self.range = range; self.vertical = vertical; self.inverted = inverted }
    public var body: some View {
        Color.clear.frame(width: vertical ? 8 : nil, height: vertical ? nil : 8).overlay { Capsule().fill(DS.line3).frame(width: vertical ? 2 : 36, height: vertical ? 36 : 2).opacity(hovering || start != nil ? 1 : 0) }
            .contentShape(.rect).onHover { hovering = $0; if $0 { (vertical ? NSCursor.resizeLeftRight : .resizeUpDown).push() } else { NSCursor.pop() } }
            .gesture(DragGesture(coordinateSpace: .global).onChanged { v in
                let s = start ?? size; start = s
                size = min(range.upperBound, max(range.lowerBound, s + (vertical ? v.translation.width : v.translation.height) * (inverted ? -1 : 1)))
            }.onEnded { _ in start = nil }).animation(DS.Motion.quick, value: hovering).accessibilityHidden(true)
    }
}

/// The black ground with a breath of light in it. Used once per window, behind the panels.
public struct Ground: View {
    public init() {}
    public var body: some View {
        ZStack {
            DS.bg
            RadialGradient(colors: [.white.opacity(0.05), .clear], center: .init(x: 0.78, y: 0.05), startRadius: 0, endRadius: 760)
            RadialGradient(colors: [.white.opacity(0.03), .clear], center: .init(x: 0.12, y: 0.95), startRadius: 0, endRadius: 620)
        }.ignoresSafeArea().accessibilityHidden(true)
    }
}
