import AppKit
import Core
import ProFormat
import Render
import SwiftUI

extension ProColor {
    var ui: Color { Color(.sRGB, red: r, green: g, blue: b, opacity: a) }
    var hex: String { String(format: "%02X%02X%02X", Int((r * 255).rounded()), Int((g * 255).rounded()), Int((b * 255).rounded())) }
    init?(hex: String, alpha: Double = 1) {
        let s = hex.trimmingCharacters(in: CharacterSet(charactersIn: "# ")); guard s.count == 6 || s.count == 3, let v = Int(s.count == 3 ? s.map { "\($0)\($0)" }.joined() : s, radix: 16) else { return nil }
        self.init(Double(v >> 16 & 255) / 255, Double(v >> 8 & 255) / 255, Double(v & 255) / 255, alpha)
    }
    /// The files keep colours as 32-bit numbers; two that look the same should count as the same.
    func looks(like o: ProColor) -> Bool { abs(r - o.r) < 0.002 && abs(g - o.g) < 0.002 && abs(b - o.b) < 0.002 && abs(a - o.a) < 0.002 }
}

/// Properties under a quiet caption.
struct PropertyGroup<Content: View, Extra: View>: View {
    let title: String, content: Content, extra: Extra
    init(_ title: String, @ViewBuilder content: () -> Content, @ViewBuilder extra: () -> Extra = { EmptyView() }) { self.title = title; self.content = content(); self.extra = extra() }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) { HStack(spacing: 0) { SectionLabel(title); extra }.frame(minHeight: 20); content }
    }
}
/// Properties that can be switched off as a whole; the details show only when on.
struct SwitchGroup<Content: View>: View {
    let title: String, isOn: Bool, set: (Bool) -> Void, content: () -> Content
    init(_ title: String, _ isOn: Bool, set: @escaping (Bool) -> Void, @ViewBuilder content: @escaping () -> Content) { self.title = title; self.isOn = isOn; self.set = set; self.content = content }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Toggle(title, isOn: Binding(get: { isOn }, set: set)).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            if isOn { content() }
        }
    }
}

/// Rarer properties, folded away until needed and remembered. The summary tells what is set inside without opening it.
struct MoreGroup<Content: View>: View {
    let title: String, summary: String, content: () -> Content
    @AppStorage private var isOpen: Bool
    @Environment(\.accessibilityReduceMotion) private var still
    init(_ title: String, _ summary: String = "", @ViewBuilder content: @escaping () -> Content) { self.title = title; self.summary = summary; self.content = content; _isOpen = AppStorage(wrappedValue: false, Self.key(title)) }
    static func key(_ title: String) -> String { "editor.more." + title }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.l) {
            Button { withAnimation(still ? nil : DS.Motion.quick) { isOpen.toggle() } } label: {
                HStack(spacing: DS.Space.m) {
                    Text(title).foregroundStyle(DS.ink); Spacer(minLength: DS.Space.m)
                    if !isOpen { Text(summary).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).truncationMode(.middle) }
                    Image(systemName: "chevron.right").font(DS.caption).foregroundStyle(DS.ink3).rotationEffect(.degrees(isOpen ? 90 : 0))
                }.frame(minHeight: DS.Height.control).contentShape(.rect)
            }.buttonStyle(.plain).accessibilityValue(isOpen ? "Open" : summary.isEmpty ? "Folded" : "Folded, \(summary)")
            if isOpen { content() }
        }
    }
}

/// A number that can be typed, stepped with the arrow keys, or dragged by its caption. Shows a dash when objects differ.
struct NumberField: View {
    let caption: String, label: String, value: Double?, unit: String, range: ClosedRange<Double>, step: Double, digits: Int, set: (Double) -> Void
    @State private var text = ""
    @State private var start: (x: Double, value: Double)?
    @FocusState private var focused: Bool
    init(_ caption: String, label: String? = nil, _ value: Double?, unit: String = "", in range: ClosedRange<Double> = -100_000...100_000, step: Double = 1, digits: Int = 1, set: @escaping (Double) -> Void) {
        self.caption = caption; self.label = label ?? caption; self.value = value; self.unit = unit; self.range = range; self.step = step; self.digits = digits; self.set = set
    }
    private func format(_ v: Double?) -> String {
        guard let v else { return "" }
        let k = pow(10, Double(digits)), r = (v * k).rounded() / k; return r == r.rounded() ? String(Int(r)) : String(r)
    }
    private func put(_ v: Double) { let r = min(range.upperBound, max(range.lowerBound, v)); if value.map({ abs($0 - r) > 1e-9 }) ?? true { set(r) }; text = format(r) }
    private func commit() { if let v = Double(text.replacingOccurrences(of: ",", with: ".").trimmingCharacters(in: .whitespaces)) { if format(value) != text { put(v) } } else { text = format(value) } }
    var body: some View {
        HStack(spacing: 5) {
            if !caption.isEmpty {
                Text(caption).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).fixedSize().contentShape(.rect)
                    .onHover { if $0 { NSCursor.resizeLeftRight.push() } else { NSCursor.pop() } }
                    .gesture(DragGesture(minimumDistance: 2).onChanged { g in
                        guard let v = value ?? start?.value else { return }
                        let s = start ?? (g.startLocation.x, v); start = s; put(s.value + ((g.location.x - s.x) / 2).rounded() * step)
                    }.onEnded { _ in start = nil })
            }
            TextField("–", text: $text).textFieldStyle(.plain).font(DS.body.monospacedDigit()).foregroundStyle(DS.ink).multilineTextAlignment(.trailing).focused($focused).onSubmit(commit)
                .onKeyPress(keys: [.upArrow, .downArrow]) { k in commit(); put((value ?? 0) + (k.key == .upArrow ? 1 : -1) * step * (k.modifiers.contains(.shift) ? 10 : 1)); return .handled }
                .accessibilityLabel(label)
            if !unit.isEmpty { Text(unit).font(DS.small).foregroundStyle(DS.ink4).fixedSize() }
        }.padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(focused ? DS.line3 : DS.line).allowsHitTesting(false) }
            .help(label).onAppear { text = format(value) }.onChange(of: value) { if !focused || start != nil { text = format(value) } else if Double(text) != value { text = format(value) } }.onChange(of: focused) { if !focused { commit() } }
    }
}

/// A choice behind a quiet button.
struct MenuField<Items: View>: View {
    let label: String, text: String, items: () -> Items
    init(_ label: String, _ text: String, @ViewBuilder items: @escaping () -> Items) { self.label = label; self.text = text; self.items = items }
    var body: some View {
        Menu(content: items) { FieldFace(text: text) }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).help(label).accessibilityLabel(label).accessibilityValue(text)
    }
}
struct FieldFace: View {
    let text: String; var font: Font = DS.body; var isWarning = false
    var body: some View {
        HStack(spacing: DS.Space.xs) { Text(text).font(font).foregroundStyle(isWarning ? DS.warn : DS.ink).lineLimit(1).truncationMode(.tail); Spacer(minLength: DS.Space.xs); Image(systemName: "chevron.up.chevron.down").font(.system(size: 9)).foregroundStyle(DS.ink3) }
            .padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line).allowsHitTesting(false) }.contentShape(.rect)
    }
}
struct Choice<T: Hashable>: View {
    let label: String, value: T?, options: [(T, String)], set: (T) -> Void
    init(_ label: String, _ value: T?, _ options: [(T, String)], set: @escaping (T) -> Void) { self.label = label; self.value = value; self.options = options; self.set = set }
    var body: some View {
        MenuField(label, options.first { $0.0 == value }?.1 ?? "–") { ForEach(options, id: \.0) { o in Button { set(o.0) } label: { if o.0 == value { Label(o.1, systemImage: "checkmark") } else { Text(o.1) } } } }
    }
}

// MARK: Colour
/// A round swatch that opens the colour popover.
struct ColorDot: View {
    let label: String, color: ProColor?, alpha: Bool, set: (ProColor) -> Void
    @State private var open = false
    init(_ label: String, _ color: ProColor?, alpha: Bool = true, set: @escaping (ProColor) -> Void) { self.label = label; self.color = color; self.alpha = alpha; self.set = set }
    var body: some View {
        Button { open = true } label: {
            Swatch(color: color, size: 22).frame(width: DS.Height.control, height: DS.Height.control).contentShape(.circle)
        }.buttonStyle(.plain).help(label).accessibilityLabel(label).accessibilityValue(color.map { "#\($0.hex)" } ?? "Mixed")
            .popover(isPresented: $open, arrowEdge: .leading) { ColorEditor(color: color ?? .white, alpha: alpha, set: set) }
    }
}
struct Swatch: View {
    let color: ProColor?, size: Double
    var body: some View {
        ZStack {
            if let color {
                if color.a < 1 { HStack(spacing: 0) { DS.ink; DS.bg }.clipShape(.circle) }
                Circle().fill(color.ui)
            } else { Image(systemName: "questionmark").font(.system(size: size * 0.45)).foregroundStyle(DS.ink3) }
            Circle().strokeBorder(DS.line3)
        }.frame(width: size, height: size)
    }
}
@MainActor final class RecentColors: ObservableObject {
    static let shared = RecentColors()
    @Published private(set) var list: [ProColor] = (UserDefaults.standard.stringArray(forKey: "editor.recentColors") ?? []).compactMap { ProColor(hex: $0) }
    func add(_ c: ProColor) {
        let c = ProColor(c.r, c.g, c.b); guard !Self.basic.contains(where: { $0.looks(like: c) }) else { return }
        list = Array(([c] + list.filter { !$0.looks(like: c) }).prefix(8)); UserDefaults.standard.set(list.map(\.hex), forKey: "editor.recentColors")
    }
    static let basic: [ProColor] = [.white, ProColor(0.75, 0.75, 0.75), ProColor(0.4, 0.4, 0.4), .black, ProColor(0.96, 0.80, 0.35), ProColor(0.93, 0.52, 0.24), ProColor(0.85, 0.26, 0.27), ProColor(0.82, 0.36, 0.60), ProColor(0.50, 0.38, 0.78), ProColor(0.24, 0.44, 0.80), ProColor(0.18, 0.62, 0.72), ProColor(0.30, 0.64, 0.40)]
}
struct ColorEditor: View {
    let alpha: Bool, set: (ProColor) -> Void
    @State private var h: Double
    @State private var s: Double
    @State private var b: Double
    @State private var a: Double
    @State private var hex: String
    @ObservedObject private var recent = RecentColors.shared
    init(color: ProColor, alpha: Bool, set: @escaping (ProColor) -> Void) {
        self.alpha = alpha; self.set = set
        let c = color.ns; _h = State(initialValue: c.hueComponent); _s = State(initialValue: c.saturationComponent); _b = State(initialValue: c.brightnessComponent); _a = State(initialValue: color.a); _hex = State(initialValue: color.hex)
    }
    private var color: ProColor { ProColor(hsb: h, s, b, a) }
    private func send() { hex = color.hex; set(color) }
    private func take(_ c: ProColor) { let n = c.ns; if n.saturationComponent > 0 { h = n.hueComponent }; s = n.saturationComponent; b = n.brightnessComponent; send() }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.l) {
            GeometryReader { g in
                ZStack(alignment: .topLeading) {
                    Color(.sRGB, red: ProColor(hsb: h, 1, 1, 1).r, green: ProColor(hsb: h, 1, 1, 1).g, blue: ProColor(hsb: h, 1, 1, 1).b)
                    LinearGradient(colors: [.white, .white.opacity(0)], startPoint: .leading, endPoint: .trailing); LinearGradient(colors: [.black.opacity(0), .black], startPoint: .top, endPoint: .bottom)
                    Circle().strokeBorder(.white, lineWidth: 2).background(Circle().strokeBorder(.black.opacity(0.4), lineWidth: 3)).frame(width: 14, height: 14).offset(x: s * g.size.width - 7, y: (1 - b) * g.size.height - 7)
                }.contentShape(.rect).gesture(DragGesture(minimumDistance: 0).onChanged { v in s = min(1, max(0, v.location.x / g.size.width)); b = 1 - min(1, max(0, v.location.y / g.size.height)); send() })
            }.frame(height: 130).clipShape(.rect(cornerRadius: DS.Radius.s, style: .continuous)).accessibilityElement().accessibilityLabel("Saturation and brightness")
            Strip(label: "Hue", value: $h, colors: (0...6).map { ProColor(hsb: Double($0) / 6, 1, 1, 1).ui }, changed: send)
            if alpha { Strip(label: "Opacity", value: $a, colors: [ProColor(hsb: h, s, b, 0).ui, ProColor(hsb: h, s, b, 1).ui], changed: send) }
            HStack(spacing: DS.Space.s) {
                TextField("Hex", text: $hex).dsField().accessibilityLabel("Hex colour").onSubmit { if let c = ProColor(hex: hex) { take(c) } else { hex = color.hex } }
                if alpha { NumberField("", label: "Opacity", a * 100, unit: "%", in: 0...100, digits: 0) { a = $0 / 100; send() }.frame(width: 72) }
                IconButton("eyedropper", "Pick from the screen") { NSColorSampler().show { c in if let c { MainActor.assumeIsolated { take(ProColor(c)) } } } }
            }
            LazyVGrid(columns: Array(repeating: GridItem(.fixed(28), spacing: 4), count: 7), spacing: 4) {
                ForEach(Array((RecentColors.basic + recent.list).enumerated()), id: \.offset) { _, c in
                    Button { take(c) } label: { Swatch(color: c, size: 20).frame(width: 28, height: 28).contentShape(.circle) }.buttonStyle(.plain).help("#\(c.hex)").accessibilityLabel("#\(c.hex)")
                }
            }
        }.padding(DS.Space.l).frame(width: 248).onDisappear { recent.add(color) }.preferredColorScheme(.dark)
    }
    private struct Strip: View {
        let label: String; @Binding var value: Double; let colors: [Color]; let changed: () -> Void
        var body: some View {
            GeometryReader { g in
                let w = g.size.width - 14
                ZStack(alignment: .leading) {
                    Capsule().fill(LinearGradient(colors: colors, startPoint: .leading, endPoint: .trailing)).overlay { Capsule(style: .circular).strokeBorder(DS.line2) }.frame(height: 10)
                    Circle().fill(.white).overlay { Circle().strokeBorder(.black.opacity(0.4)) }.frame(width: 14, height: 14).offset(x: value * w)
                }.frame(maxHeight: .infinity).contentShape(.rect).gesture(DragGesture(minimumDistance: 0).onChanged { value = min(1, max(0, ($0.location.x - 7) / w)); changed() })
            }.frame(height: 16).accessibilityElement().accessibilityLabel(label).accessibilityValue("\(Int(value * 100)) percent").accessibilityAdjustableAction { value = min(1, max(0, value + ($0 == .increment ? 0.05 : -0.05))); changed() }
        }
    }
}
extension ProColor {
    init(hsb h: Double, _ s: Double, _ b: Double, _ a: Double) {
        let i = (h * 6).truncatingRemainder(dividingBy: 6), c = b * s, x = c * (1 - abs(i.truncatingRemainder(dividingBy: 2) - 1)), m = b - c
        let (r, g, u) = i < 1 ? (c, x, 0.0) : i < 2 ? (x, c, 0) : i < 3 ? (0, c, x) : i < 4 ? (0, x, c) : i < 5 ? (x, 0, c) : (c, 0, x)
        self.init(r + m, g + m, u + m, a)
    }
}

struct GradientEditor: View {
    let gradient: ProGradient, set: (ProGradient) -> Void
    @State private var picked = 0
    private func change(_ f: (inout ProGradient) -> Void) { var g = gradient; f(&g); if g != gradient { set(g) } }
    var body: some View {
        let i = min(picked, max(0, gradient.stops.count - 1)), sorted = gradient.stops.sorted { $0.position < $1.position }
        VStack(alignment: .leading, spacing: DS.Space.m) {
            HStack(spacing: DS.Space.s) {
                Choice("Gradient type", gradient.kind, [(.linear, "Linear"), (.radial, "Radial"), (.angle, "Angular")]) { k in change { $0.kind = k } }
                if gradient.kind != .radial { NumberField("Angle", gradient.angle, unit: "°", in: 0...360, digits: 0) { v in change { $0.angle = v } } }
            }
            GeometryReader { g in
                let w = Double(g.size.width) - 16, part = { (x: Double) -> Double in (min(1, max(0, (x - 8) / w)) * 100).rounded() / 100 }
                ZStack(alignment: .topLeading) {
                    Capsule().fill(LinearGradient(stops: sorted.map { .init(color: $0.color.ui, location: min(1, max(0, $0.position))) }, startPoint: .leading, endPoint: .trailing)).overlay { Capsule(style: .circular).strokeBorder(DS.line2) }.frame(height: 16).padding(.horizontal, 2)
                        .contentShape(.rect).onTapGesture(count: 1, coordinateSpace: .local) { p in add(at: part(p.x)) }.help("Click to add a colour")
                    ForEach(gradient.stops.indices, id: \.self) { n in
                        Circle().fill(gradient.stops[n].color.ui).overlay { Circle().strokeBorder(.white, lineWidth: n == i ? 3 : 1.5) }.shadow(radius: 1).frame(width: 16, height: 16).offset(x: min(1, max(0, gradient.stops[n].position)) * w, y: 18)
                            .gesture(DragGesture(minimumDistance: 0, coordinateSpace: .named("bar")).onChanged { v in picked = n; if abs(v.translation.width) > 2 { change { $0.stops[n].position = part(v.location.x) } } })
                            .accessibilityLabel("Colour \(n + 1) at \(Int(gradient.stops[n].position * 100)) percent")
                    }
                }.coordinateSpace(name: "bar")
            }.frame(height: 36)
            if gradient.stops.indices.contains(i) {
                HStack(spacing: DS.Space.s) {
                    ColorDot("Colour of this stop", gradient.stops[i].color) { c in change { $0.stops[i].color = c } }
                    NumberField("At", label: "Position", gradient.stops[i].position * 100, unit: "%", in: 0...100, digits: 0) { v in change { $0.stops[i].position = v / 100 } }
                    IconButton("arrow.left.arrow.right", "Reverse colours") { change { g in g.stops = g.stops.map { ProGradient.Stop($0.color, 1 - $0.position, blend: $0.blend) }.reversed() } }
                    IconButton("minus", "Remove this colour") { change { if $0.stops.count > 2 { $0.stops.remove(at: i) } }; picked = 0 }.disabled(gradient.stops.count < 3)
                }
            }
        }
    }
    private func add(at p: Double) {
        let s = gradient.stops.sorted { $0.position < $1.position }, a = s.last { $0.position <= p } ?? s.first, b = s.first { $0.position >= p } ?? s.last
        guard let a, let b else { return }
        let t = b.position > a.position ? (p - a.position) / (b.position - a.position) : 0
        func mix(_ x: Double, _ y: Double) -> Double { x + (y - x) * t }
        let m = ProColor(mix(a.color.r, b.color.r), mix(a.color.g, b.color.g), mix(a.color.b, b.color.b), mix(a.color.a, b.color.a))
        change { $0.stops.append(.init(m, (p * 100).rounded() / 100)) }; picked = gradient.stops.count
    }
}

struct ShadowEditor: View {
    let shadow: ProShadow, set: (ProShadow) -> Void
    private func change(_ f: (inout ProShadow) -> Void) { var s = shadow; f(&s); set(s) }
    var body: some View {
        VStack(spacing: DS.Space.s) {
            HStack(spacing: DS.Space.s) {
                ColorDot("Shadow colour", shadow.color, alpha: false) { c in change { $0.color = c } }
                NumberField("Opacity", shadow.opacity * 100, unit: "%", in: 0...100, digits: 0) { v in change { $0.opacity = v / 100 } }
            }
            HStack(spacing: DS.Space.s) { NumberField("Offset", shadow.offset, in: 0...200) { v in change { $0.offset = v } }; NumberField("Blur", shadow.blur, in: 0...200) { v in change { $0.blur = v } } }
            NumberField("Angle", shadow.angle, unit: "°", in: 0...360, digits: 0) { v in change { $0.angle = v } }
        }
    }
}

// MARK: Fonts
@MainActor enum FontList {
    static let families: [String] = NSFontManager.shared.availableFontFamilies.filter { !$0.hasPrefix(".") }.sorted { $0.localizedStandardCompare($1) == .orderedAscending }
    static func faces(_ family: String) -> [(name: String, title: String)] { (NSFontManager.shared.availableMembers(ofFontFamily: family) ?? []).compactMap { m in (m.first as? String).map { ($0, m.count > 1 ? m[1] as? String ?? $0 : $0) } } }
    static var recent: [String] { get { (UserDefaults.standard.stringArray(forKey: "editor.recentFonts") ?? []).filter(families.contains) } set { UserDefaults.standard.set(Array(newValue.prefix(5)), forKey: "editor.recentFonts") } }
}
struct FontPicker: View {
    /// Nil when several fonts are in use.
    let family: String?, isMissing: Bool, set: (String) -> Void
    @State private var open = false
    var body: some View {
        Button { open = true } label: { FieldFace(text: family ?? "Several fonts", isWarning: isMissing) }.buttonStyle(.plain).help(isMissing ? "“\(family ?? "")” is not installed on this Mac. The slide shows a similar font and keeps the name." : "Font").accessibilityLabel("Font").accessibilityValue(family ?? "Several fonts")
            .popover(isPresented: $open, arrowEdge: .leading) { FontMenu(current: family) { f in FontList.recent = [f] + FontList.recent.filter { $0 != f }; set(f) } }
    }
}
struct FontMenu: View {
    let current: String?, set: (String) -> Void
    @State private var query = ""
    @FocusState private var searching: Bool
    var body: some View {
        let found = query.isEmpty ? FontList.families : FontList.families.filter { $0.localizedCaseInsensitiveContains(query) }
        VStack(spacing: 0) {
            TextField("Search fonts", text: $query).dsField().focused($searching).padding(DS.Space.m).onSubmit { if let f = found.first { set(f) } }
            ScrollViewReader { r in
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 0) {
                        if query.isEmpty, !FontList.recent.isEmpty { SectionLabel("Recent").padding(.horizontal, DS.Space.m).padding(.vertical, DS.Space.xs); ForEach(FontList.recent, id: \.self) { row($0) }; SectionLabel("All").padding(.horizontal, DS.Space.m).padding(.vertical, DS.Space.xs) }
                        ForEach(found, id: \.self) { row($0).id("all." + $0) }
                    }.padding(.horizontal, DS.Space.s).padding(.bottom, DS.Space.s)
                }.onAppear { searching = true; if let current { r.scrollTo("all." + current, anchor: .center) } }
            }
        }.frame(width: 270, height: 380).preferredColorScheme(.dark)
    }
    private func row(_ f: String) -> some View { Button { set(f) } label: { Text(f).font(.custom(f, fixedSize: 14)).lineLimit(1).dsRow(selected: f == current) }.buttonStyle(.plain) }
}
