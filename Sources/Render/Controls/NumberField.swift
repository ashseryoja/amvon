import SwiftUI

/// How numbers are written and read everywhere: a point or a comma, no spaces between thousands.
public enum Numbers {
    public static func text(_ v: Double, digits: Int) -> String {
        guard v.isFinite else { return "" }
        let r = rounded(v, digits); return r == r.rounded() && abs(r) < 1e15 ? String(Int(r)) : String(r)
    }
    public static func rounded(_ v: Double, _ digits: Int) -> Double { let k = pow(10, Double(digits)); return (v * k).rounded() / k }
    /// Reads “5”, “5,5”, “ 5 s”. Nil when there is no number.
    public static func read(_ s: String) -> Double? {
        let t = s.replacingOccurrences(of: ",", with: ".").replacingOccurrences(of: "−", with: "-").trimmingCharacters(in: CharacterSet.decimalDigits.union(.init(charactersIn: ".-+")).inverted)
        return Double(t).flatMap { $0.isFinite ? $0 : nil }
    }
}

/// How big a field is: `regular` in windows and inspectors, `small` in the bars of panels.
public enum FieldSize: Sendable {
    case regular, small
    var height: Double { self == .regular ? DS.Height.control : 28 }
    var fontSize: Double { self == .regular ? 13 : 12 }
    var inset: Double { self == .regular ? DS.Space.m : 7 }
}

/// How a field writes: numbers and times with digits of one width, so that nothing moves while they change; names like all other words.
public enum FieldFont: Sendable {
    case digits, words
    public func of(_ size: Double) -> NSFont { self == .digits ? DSFonts.digits(size) : DSFonts.words(size) }
}

/// A number: type it, step it with ↑ and ↓ (⇧ for ten) or the small arrows, or drag its caption. Shows a dash when objects differ.
public struct NumberField: View {
    let label: String, caption: String, unit: String, value: Double?, range: ClosedRange<Double>, step: Double, digits: Int, width: CGFloat?, size: FieldSize, isOptional: Bool, set: (Double?) -> Void
    @State private var isTyping = false
    @State private var isHovered = false
    @State private var start: (x: Double, value: Double)?
    @Environment(\.takesTypingAtOnce) private var atOnce

    /// `label` is its name for the tooltip and VoiceOver, `caption` a word shown inside. Without `width` it takes the room there is.
    public init(_ label: String, _ value: Double?, caption: String = "", in range: ClosedRange<Double> = -100_000...100_000, step: Double = 1, digits: Int = 0, unit: String = "", width: CGFloat? = nil, size: FieldSize = .regular, set: @escaping (Double) -> Void) {
        self.init(label, value, caption: caption, in: range, step: step, digits: digits, unit: unit, width: width, size: size, isOptional: false) { if let v = $0 { set(v) } }
    }
    public init(_ label: String, _ value: Binding<Double>, caption: String = "", in range: ClosedRange<Double> = -100_000...100_000, step: Double = 1, digits: Int = 0, unit: String = "", width: CGFloat? = nil, size: FieldSize = .regular) {
        self.init(label, value.wrappedValue, caption: caption, in: range, step: step, digits: digits, unit: unit, width: width, size: size) { value.wrappedValue = $0 }
    }
    /// A number that may be left open: an empty field sets nil. `none` is what it says then.
    public init(optional label: String, _ value: Double?, none: String = "No limit", caption: String = "", in range: ClosedRange<Double>, step: Double = 1, digits: Int = 0, width: CGFloat? = nil, set: @escaping (Double?) -> Void) {
        self.init(label, value, caption: caption, in: range, step: step, digits: digits, unit: "", width: width, size: .regular, isOptional: true, set: set); empty = none
    }
    private init(_ label: String, _ value: Double?, caption: String, in range: ClosedRange<Double>, step: Double, digits: Int, unit: String, width: CGFloat?, size: FieldSize, isOptional: Bool, set: @escaping (Double?) -> Void) {
        self.label = label; self.value = value; self.caption = caption; self.range = range; self.step = step; self.digits = digits; self.unit = unit; self.width = width; self.size = size; self.isOptional = isOptional; self.set = set
    }
    private var empty = "–"

    private func text(_ v: Double?) -> String { v.map { Numbers.text($0, digits: digits) } ?? "" }
    private func fitted(_ v: Double) -> Double { Numbers.rounded(min(range.upperBound, max(range.lowerBound, v)), digits) }
    private func put(_ v: Double) { let n = fitted(v); if value.map({ abs($0 - n) > 1e-9 }) ?? true { set(n) } }
    /// What typing leaves: the number, or what was there when it cannot be read.
    private func finish(_ s: String) -> String {
        if isOptional, s.trimmingCharacters(in: .whitespaces).isEmpty { if value != nil { set(nil) }; return "" }
        guard s != text(value), let v = Numbers.read(s) else { return text(value) }
        put(v); return text(fitted(v))
    }
    private func stepped(_ s: String, _ by: Double) -> String? {
        guard let from = Numbers.read(s) ?? value else { return isOptional ? nil : "" }
        let n = fitted(from + by * step); put(n); return text(n)
    }

    public var body: some View {
        HStack(spacing: 5) {
            if !caption.isEmpty { Text(caption).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).fixedSize().contentShape(.rect).modifier(Scrub(value: value, step: step, start: $start, put: put)).accessibilityHidden(true) }
            Entry(shown: text(value), prompt: empty, label: label, fontSize: size.fontSize, isTyping: $isTyping, typed: { s in if atOnce, let v = Numbers.read(s), range.contains(v) { put(v) } }, finish: finish, step: stepped)
            if isOptional, value != nil { Button { set(nil) } label: { Image(systemName: "xmark.circle.fill").font(DS.small).foregroundStyle(DS.ink3) }.buttonStyle(.plain).help(empty).accessibilityLabel("\(empty): \(label)") } else { ending }
        }
        .padding(.leading, size.inset).padding(.trailing, size.inset - 2).modifier(EntryFrame(isTyping: isTyping, isWrong: false, height: size.height)).frame(width: width)
        .onHover { isHovered = $0 }.help(unit.isEmpty ? label : "\(label), \(unit)")
    }
    /// The unit; while the pointer is here, small arrows in its place.
    private var ending: some View {
        let arrows = isHovered && value != nil
        return ZStack(alignment: .trailing) {
            Text(unit).font(DS.small).foregroundStyle(DS.ink4).fixedSize().opacity(arrows ? 0 : 1)
            if arrows { Stepping(raise: { _ = stepped("", 1) }, lower: { _ = stepped("", -1) }) }
        }.frame(minWidth: Stepping.width, alignment: .trailing)
    }
}

/// Dragging a caption sideways changes its number.
private struct Scrub: ViewModifier {
    let value: Double?, step: Double
    @Binding var start: (x: Double, value: Double)?
    let put: (Double) -> Void
    func body(content: Content) -> some View {
        content.pointerCursor(.resizeLeftRight).gesture(DragGesture(minimumDistance: 2).onChanged { g in
            guard let v = value ?? start?.value else { return }
            let s = start ?? (g.startLocation.x, v); start = s; put(s.value + ((g.location.x - s.x) / 2).rounded() * step)
        }.onEnded { _ in start = nil })
    }
}
/// Two small arrows, one above the other. Holding one goes on.
private struct Stepping: View {
    static let width = 11.0
    let raise: () -> Void, lower: () -> Void
    var body: some View {
        VStack(spacing: 0) { arrow("chevron.up", raise); arrow("chevron.down", lower) }.buttonRepeatBehavior(.enabled).accessibilityHidden(true) // VoiceOver uses ↑ and ↓
    }
    private func arrow(_ s: String, _ act: @escaping () -> Void) -> some View {
        Button(action: act) { Image(systemName: s).font(.system(size: 7, weight: .semibold)).foregroundStyle(DS.ink2).frame(width: Self.width + 4, height: 12).contentShape(.rect) }.buttonStyle(.plain)
    }
}

private struct TakesTypingAtOnce: EnvironmentKey { static let defaultValue = false }
public extension EnvironmentValues {
    /// For pages that show at once what is typed: a value counts with every letter, not only when typing ends.
    var takesTypingAtOnce: Bool { get { self[TakesTypingAtOnce.self] } set { self[TakesTypingAtOnce.self] = newValue } }
}
public extension View {
    /// Another pointer over this view.
    func pointerCursor(_ c: NSCursor) -> some View { modifier(PointerCursor(cursor: c)) }
}
private struct PointerCursor: ViewModifier {
    let cursor: NSCursor
    @State private var inside = false
    func body(content: Content) -> some View {
        content.onHover { h in guard h != inside else { return }; inside = h; if h { cursor.push() } else { NSCursor.pop() } }.onDisappear { if inside { inside = false; NSCursor.pop() } }
    }
}

/// Any other value that is typed: a time, a port, a list of bytes. What cannot be read gets a red edge and goes back to what it was.
public struct ValueField<Value: Equatable>: View {
    let label: String, help: String, prompt: String, width: CGFloat?, size: FieldSize, alignment: NSTextAlignment, letters: FieldFont, text: (Value) -> String, parse: (String) -> Value?, step: ((Value, Double) -> Value)?
    @Binding var value: Value
    @State private var isTyping = false
    @State private var isWrong = false
    @Environment(\.takesTypingAtOnce) private var atOnce
    public init(_ label: String, _ value: Binding<Value>, prompt: String = "", help: String? = nil, width: CGFloat? = nil, size: FieldSize = .regular, alignment: NSTextAlignment = .right, letters: FieldFont = .digits, step: ((Value, Double) -> Value)? = nil, text: @escaping (Value) -> String, parse: @escaping (String) -> Value?) {
        self.label = label; _value = value; self.prompt = prompt; self.help = help ?? label; self.width = width; self.size = size; self.alignment = alignment; self.letters = letters; self.step = step; self.text = text; self.parse = parse
    }
    public var body: some View {
        Entry(shown: text(value), prompt: prompt, label: label, alignment: alignment, fontSize: size.fontSize, letters: letters, isTyping: $isTyping,
              typed: { s in let v = parse(s); isWrong = v == nil && !s.isEmpty; if atOnce, let v, v != value { value = v } },
              finish: { s in isWrong = false; guard let v = parse(s) else { return text(value) }; if v != value { value = v }; return text(v) },
              step: step.map { f in { s, by in let n = f(parse(s) ?? value, by); if n != value { value = n }; return text(n) } })
            .padding(.horizontal, size.inset).modifier(EntryFrame(isTyping: isTyping, isWrong: isWrong, height: size.height)).frame(width: width).help(help)
    }
}
