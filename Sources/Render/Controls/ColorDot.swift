import AppKit
import ProFormat
import SwiftUI

public extension ProColor {
    var ui: Color { Color(.sRGB, red: r, green: g, blue: b, opacity: a) }
    var hex: String { String(format: "%02X%02X%02X", Int((r * 255).rounded()), Int((g * 255).rounded()), Int((b * 255).rounded())) }
    init?(hex: String, alpha: Double = 1) {
        let s = hex.trimmingCharacters(in: CharacterSet(charactersIn: "# ")); guard s.count == 6 || s.count == 3, let v = Int(s.count == 3 ? s.map { "\($0)\($0)" }.joined() : s, radix: 16) else { return nil }
        self.init(Double(v >> 16 & 255) / 255, Double(v >> 8 & 255) / 255, Double(v & 255) / 255, alpha)
    }
    init(hsb h: Double, _ s: Double, _ b: Double, _ a: Double) {
        let i = (h * 6).truncatingRemainder(dividingBy: 6), c = b * s, x = c * (1 - abs(i.truncatingRemainder(dividingBy: 2) - 1)), m = b - c
        let (r, g, u) = i < 1 ? (c, x, 0.0) : i < 2 ? (x, c, 0) : i < 3 ? (0, c, x) : i < 4 ? (0, x, c) : i < 5 ? (x, 0, c) : (c, 0, x)
        self.init(r + m, g + m, u + m, a)
    }
    /// The files keep colours as 32-bit numbers; two that look the same should count as the same.
    func looks(like o: ProColor) -> Bool { abs(r - o.r) < 0.002 && abs(g - o.g) < 0.002 && abs(b - o.b) < 0.002 && abs(a - o.a) < 0.002 }
}

/// A round swatch that opens the colour popover.
public struct ColorDot: View {
    let label: String, color: ProColor?, alpha: Bool, set: (ProColor) -> Void
    @State private var open = false
    /// `color` nil: the chosen things differ. `alpha`: see-through colours make sense here.
    public init(_ label: String, _ color: ProColor?, alpha: Bool = true, set: @escaping (ProColor) -> Void) { self.label = label; self.color = color; self.alpha = alpha; self.set = set }
    public init(_ label: String, _ color: Binding<ProColor>, alpha: Bool = true) { self.init(label, color.wrappedValue, alpha: alpha) { color.wrappedValue = $0 } }
    public var body: some View {
        Button { open = true } label: {
            Swatch(color, size: 22).frame(width: DS.Height.control, height: DS.Height.control).contentShape(.circle)
        }.buttonStyle(.plain).help(label).accessibilityLabel(label).accessibilityValue(color.map { "#\($0.hex)" } ?? "Mixed")
            .popover(isPresented: $open, arrowEdge: .leading) { ColorEditor(color: color ?? .white, alpha: alpha, set: set) }
    }
}
/// A colour as a small disc, half over white and half over black where it is see-through.
public struct Swatch: View {
    let color: ProColor?, size: Double
    public init(_ color: ProColor?, size: Double) { self.color = color; self.size = size }
    public var body: some View {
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
                if alpha { NumberField("Opacity", a * 100, in: 0...100, unit: "%", width: 72) { a = $0 / 100; send() } }
                IconButton("eyedropper", "Pick from the screen") { NSColorSampler().show { c in if let c { MainActor.assumeIsolated { take(ProColor(c)) } } } }
            }
            LazyVGrid(columns: Array(repeating: GridItem(.fixed(28), spacing: 4), count: 7), spacing: 4) {
                ForEach(Array((RecentColors.basic + recent.list).enumerated()), id: \.offset) { _, c in
                    Button { take(c) } label: { Swatch(c, size: 20).frame(width: 28, height: 28).contentShape(.circle) }.buttonStyle(.plain).help("#\(c.hex)").accessibilityLabel("#\(c.hex)")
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
