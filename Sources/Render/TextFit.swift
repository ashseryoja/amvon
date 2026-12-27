import AppKit
import Core
import ProFormat
import SwiftUI

/// How big the words of a box are: one size, or as big as the box allows, between two limits that may both be left open.
///
/// In the file this is ProPresenter's own scaling: the stored size is the biggest one (text down), the smallest one (text up) or only a hint (up and down).
/// It knows one limit at a time, so with two the smallest is kept beside them, see `ProElement.smallestText`.
public struct TextFit: Equatable, Sendable {
    public var fills: Bool
    /// The size when it is fixed.
    public var size: Double
    public var smallest: Double?, largest: Double?
    /// All letters have one size. Otherwise they keep their proportions, and the sizes here are those of the biggest ones.
    public var isEven = true
    public init(fills: Bool, size: Double, smallest: Double? = nil, largest: Double? = nil) { self.fills = fills; self.size = size; self.smallest = smallest; self.largest = largest }
    public init(_ e: ProElement) {
        let t = RichText.styled(e), s = t.length > 0 ? RichText.biggest(t) : (RichText.baseAttributes(e)[.font] as? NSFont)?.pointSize ?? 80
        switch e.textScaling {
        case .none, .container: self.init(fills: false, size: s)
        case .fontDown: self.init(fills: true, size: s, smallest: e.smallestText.map { min($0, s) }, largest: s)
        case .fontUp: self.init(fills: true, size: s, smallest: s)
        case .fontBoth: self.init(fills: true, size: s)
        }
        t.enumerateAttribute(.font, in: t.fullRange) { f, _, stop in if abs(((f as? NSFont)?.pointSize ?? 12) - s) > 0.01 { isEven = false; stop.pointee = true } }
    }
    /// The smallest the letters can get. Nil: as small as they have to be.
    public var least: Double? { fills ? smallest : size }
    private var stored: Double { fills ? largest ?? smallest ?? size : size }

    /// Limits never cross: the one just changed pushes the other.
    public mutating func setSmallest(_ v: Double?) { smallest = v; if let v, let l = largest, l < v { largest = v } }
    public mutating func setLargest(_ v: Double?) { largest = v; if let v, let s = smallest, s > v { smallest = v } }

    public func put(in e: inout ProElement) {
        let old = TextFit(e), k = stored / old.size
        if abs(k - 1) > 1e-6 || isEven && !old.isEven {
            func resized(_ f: NSFont) -> NSFont { NSFont(descriptor: f.fontDescriptor, size: isEven ? stored : (f.pointSize * k * 10).rounded() / 10) ?? f }
            let t = NSMutableAttributedString(attributedString: RichText.styled(e)); var a = RichText.baseAttributes(e)
            RichText.styled(e).enumerateAttribute(.font, in: t.fullRange) { f, r, _ in t.addAttribute(.font, value: resized(f as? NSFont ?? .systemFont(ofSize: 12)), range: r) }
            a[.font] = resized(a[.font] as? NSFont ?? .systemFont(ofSize: size)); RichText.store(t, in: &e, emptyStyle: a)
        }
        let mode: ProElement.Scaling = !fills ? (e.textScaling == .container ? .container : .none) : largest != nil ? .fontDown : smallest != nil ? .fontUp : .fontBoth
        if e.textScaling != mode { e.textScaling = mode }
        let least = fills && largest != nil ? smallest : nil; if e.smallestText != least { e.smallestText = least }
    }
    public static func edit(_ e: inout ProElement, _ change: (inout TextFit) -> Void) { var f = TextFit(e); let old = f; change(&f); if f != old { f.put(in: &e) } }
    /// How big the biggest letters are now.
    public static func shown(_ e: ProElement) -> Double { let l = TextLayout(e); return l.text.length > 0 ? RichText.biggest(l.text) : TextFit(e).size }
}

/// Boxes of stage layouts keep the same in fields of their own.
public extension TextFit {
    init(_ b: StageLayoutSpec.Box) {
        let grows = b.growsText == true; self.init(fills: b.fitsText, size: b.size)
        if fills { largest = grows ? nil : b.size; smallest = b.smallest }
    }
    func put(in b: inout StageLayoutSpec.Box) {
        b.fitsText = fills; b.size = fills ? largest ?? smallest ?? size : size
        b.growsText = fills && largest == nil ? true : nil; b.smallest = fills ? smallest : nil
    }
}

/// The size of a text, the same wherever text is edited: fixed, or filling its box between two limits.
public struct TextFitFields: View {
    public typealias Change = (inout TextFit) -> Void
    let fit: TextFit?, shown: Double?, fits: Bool, change: (@escaping Change) -> Void
    /// `fit`: nil when several texts differ. `shown`: how big the letters are now. `fits`: false when the words are cut off. `change`: is to be done to every text, see `TextFit.edit`.
    public init(_ fit: TextFit?, shown: Double? = nil, fits: Bool = true, change: @escaping (@escaping Change) -> Void) { self.fit = fit; self.shown = shown; self.fits = fits; self.change = change }
    public var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            Segments(Binding<Bool?> { fit?.fills } set: { v in if let v { change { $0.fills = v } } }, [.init(false, "Fixed size"), .init(true, "Fill the box")])
            if fit?.fills == true {
                HStack(spacing: DS.Space.s) {
                    LimitField("Min", "Smallest size", fit?.smallest) { v in change { $0.setSmallest(v) } }
                    LimitField("Max", "Biggest size", fit?.largest) { v in change { $0.setLargest(v) } }
                }
                LimitSlider(smallest: fit?.smallest, largest: fit?.largest) { f in change(f) }
            } else { HStack(spacing: DS.Space.m) {
                SlimSlider("Text size", value: Binding { min(LimitSlider.top, max(LimitSlider.bottom, fit?.size ?? LimitSlider.bottom)) } set: { v in change { $0.size = v.rounded(); $0.isEven = true; $0.fills = false } }, in: LimitSlider.bottom...LimitSlider.top)
                LimitField("Size", "Text size", fit.flatMap { $0.isEven ? $0.size : nil }, isOptional: false) { v in if let v { change { $0.size = v; $0.isEven = true; $0.fills = false } } }.frame(width: 104)
            } }
            if !fits { Label("The text does not fit its box", systemImage: "exclamationmark.triangle").font(DS.small).foregroundStyle(DS.warn) }
            else if fit?.fills == true, let shown { Text("Now \(Int(shown.rounded()))").font(DS.small).monospacedDigit().foregroundStyle(DS.ink3).help("The size of the letters on this slide") }
        }
    }
}
/// Both limits on one line. A handle at its end of the line means no limit there.
struct LimitSlider: View {
    let smallest: Double?, largest: Double?, change: (@escaping TextFitFields.Change) -> Void
    @State private var grabbed: Bool? // true: the handle of the biggest size
    static let bottom = 10.0, top = 300.0
    /// The size at a place on the line, 0…1. Nil at the end where the limit is open.
    static func size(at t: Double, isLargest: Bool) -> Double? { let v = (bottom + min(1, max(0, t)) * (top - bottom)).rounded(); return isLargest ? (v >= top ? nil : v) : (v <= bottom ? nil : v) }
    private func place(_ v: Double?, _ open: Double) -> Double { v.map { min(1, max(0, ($0 - Self.bottom) / (Self.top - Self.bottom))) } ?? open }
    var body: some View {
        GeometryReader { g in
            let w = max(g.size.width - 12, 1), a = place(smallest, 0), z = place(largest, 1)
            ZStack(alignment: .leading) {
                Capsule().fill(DS.line2).frame(height: 3); Capsule().fill(.white).frame(width: max(0, z - a) * w, height: 3).offset(x: 6 + a * w)
                handle("Smallest size", smallest, a * w, false); handle("Biggest size", largest, z * w, true)
            }.frame(maxHeight: .infinity).contentShape(.rect).gesture(DragGesture(minimumDistance: 0).onChanged { d in
                let t = (d.location.x - 6) / w, big = grabbed ?? (abs(t - z) < abs(t - a) || abs(t - z) == abs(t - a) && t > z); if grabbed == nil { grabbed = big }
                let v = Self.size(at: t, isLargest: big); if v != (big ? largest : smallest) { change { big ? $0.setLargest(v) : $0.setSmallest(v) } }
            }.onEnded { _ in grabbed = nil })
        }.frame(height: 18)
    }
    private func handle(_ label: String, _ v: Double?, _ x: Double, _ big: Bool) -> some View {
        Circle().fill(v == nil ? DS.bg : .white).overlay { Circle().strokeBorder(.white, lineWidth: 1.5) }.frame(width: 12, height: 12).scaleEffect(grabbed == big ? 1.2 : 1).offset(x: x)
            .accessibilityElement().accessibilityLabel(label).accessibilityValue(v.map { "\(Int($0))" } ?? "No limit")
            .accessibilityAdjustableAction { d in let n = (v ?? (big ? Self.top : Self.bottom)) + (d == .increment ? 5 : -5); change { big ? $0.setLargest(n >= Self.top ? nil : n) : $0.setSmallest(n <= Self.bottom ? nil : n) } }
    }
}
/// A size that may be left open. Taken over on Return or when the field is left; ↑ and ↓ change it by one, with ⇧ by ten.
struct LimitField: View {
    let caption: String, label: String, value: Double?, isOptional: Bool, set: (Double?) -> Void
    @State private var text = ""
    @FocusState private var focused: Bool
    init(_ caption: String, _ label: String, _ value: Double?, isOptional: Bool = true, set: @escaping (Double?) -> Void) { self.caption = caption; self.label = label; self.value = value; self.isOptional = isOptional; self.set = set }
    static let range = 1.0...2000.0
    private func format(_ v: Double?) -> String { v.map { $0 == $0.rounded() ? String(Int($0)) : String(($0 * 10).rounded() / 10) } ?? "" }
    /// Nil: nothing to do. An empty field takes the limit away.
    static func read(_ s: String, isOptional: Bool) -> Double?? {
        let t = s.replacingOccurrences(of: ",", with: ".").trimmingCharacters(in: .whitespaces)
        if t.isEmpty { return isOptional ? .some(nil) : nil }
        return Double(t).flatMap { $0.isFinite ? .some(min(range.upperBound, max(range.lowerBound, $0))) : nil }
    }
    private func commit() {
        guard text != format(value), let v = Self.read(text, isOptional: isOptional) else { text = format(value); return }
        text = format(v); if v != value { set(v) }
    }
    var body: some View {
        HStack(spacing: 5) {
            Text(caption).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).fixedSize().accessibilityHidden(true)
            TextField(isOptional ? "No limit" : "–", text: $text).textFieldStyle(.plain).font(DS.body.monospacedDigit()).foregroundStyle(DS.ink).multilineTextAlignment(.trailing).focused($focused).onSubmit(commit)
                .onKeyPress(keys: [.upArrow, .downArrow]) { k in
                    commit(); guard let v = value else { return .ignored }
                    let n = min(Self.range.upperBound, max(Self.range.lowerBound, v + (k.key == .upArrow ? 1 : -1) * (k.modifiers.contains(.shift) ? 10 : 1))); text = format(n); if n != v { set(n) }; return .handled
                }.accessibilityLabel(label)
            if isOptional, value != nil { Button { text = ""; set(nil) } label: { Image(systemName: "xmark.circle.fill").font(DS.small).foregroundStyle(DS.ink3) }.buttonStyle(.plain).help("No limit").accessibilityLabel("Take the limit away: \(label)") }
        }.padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(focused ? DS.line3 : DS.line).allowsHitTesting(false) }
            .help(label).onAppear { text = format(value) }.onChange(of: value) { text = format(value) }.onChange(of: focused) { if !focused { commit() } }
    }
}
