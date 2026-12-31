import AppKit
import Core
import ProFormat
import Render
import SwiftUI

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

// MARK: Colour
struct GradientEditor: View {
    let gradient: ProGradient, set: (ProGradient) -> Void
    @State private var picked = 0
    private func change(_ f: (inout ProGradient) -> Void) { var g = gradient; f(&g); if g != gradient { set(g) } }
    var body: some View {
        let i = min(picked, max(0, gradient.stops.count - 1)), sorted = gradient.stops.sorted { $0.position < $1.position }
        VStack(alignment: .leading, spacing: DS.Space.m) {
            HStack(spacing: DS.Space.s) {
                Choice("Gradient type", gradient.kind, [(.linear, "Linear"), (.radial, "Radial"), (.angle, "Angular")]) { k in change { $0.kind = k } }
                if gradient.kind != .radial { NumberField("Angle", gradient.angle, caption: "Angle", in: 0...360, unit: "°") { v in change { $0.angle = v } } }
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
                    NumberField("Position", gradient.stops[i].position * 100, caption: "At", in: 0...100, unit: "%") { v in change { $0.stops[i].position = v / 100 } }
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
                NumberField("Opacity", shadow.opacity * 100, caption: "Opacity", in: 0...100, unit: "%") { v in change { $0.opacity = v / 100 } }
            }
            HStack(spacing: DS.Space.s) { NumberField("Offset", shadow.offset, caption: "Offset", in: 0...200, digits: 1) { v in change { $0.offset = v } }; NumberField("Blur", shadow.blur, caption: "Blur", in: 0...200, digits: 1) { v in change { $0.blur = v } } }
            NumberField("Angle", shadow.angle, caption: "Angle", in: 0...360, unit: "°") { v in change { $0.angle = v } }
        }
    }
}
