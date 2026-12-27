import CoreGraphics
import Foundation
import Core
import ProFormat

// Typed accessors for everything a slide object can carry beyond ProFormat's basics. Like those, each setter patches
// single fields and keeps what it does not know. Field numbers were checked on copies of real files.

extension WireMessage {
    /// Protobuf leaves zero values out; so do we.
    mutating func setNonZero(_ n: Int, _ v: Double) { set(n, double: v == 0 ? nil : v) }
    mutating func setNonZero(_ n: Int, _ v: Int) { set(n, int: v == 0 ? nil : v) }
    static func identifier(_ id: String) -> WireMessage { var m = WireMessage(); m.set(1, string: id); return m }
}

// MARK: Values
public struct ProInsets: Hashable, Sendable {
    public var left, right, top, bottom: Double
    public init(left: Double = 0, right: Double = 0, top: Double = 0, bottom: Double = 0) { (self.left, self.right, self.top, self.bottom) = (left, right, top, bottom) }
}

public struct ProGradient: Hashable, Sendable {
    public enum Kind: Int, Sendable, CaseIterable { case linear = 0, radial = 1, angle = 2 }
    public struct Stop: Hashable, Sendable {
        public var color: ProColor; public var position: Double; public var blend: Double
        public init(_ color: ProColor, _ position: Double, blend: Double = 0.5) { self.color = color; self.position = position; self.blend = blend }
    }
    public var kind: Kind, angle: Double, length: Double, stops: [Stop]
    public init(kind: Kind = .linear, angle: Double = 270, length: Double = 1, stops: [Stop] = [Stop(ProColor(0.16, 0.45, 0.62), 0), Stop(ProColor(0.05, 0.12, 0.22), 1)]) {
        self.kind = kind; self.angle = angle; self.length = length; self.stops = stops
    }
    public init(raw: WireMessage) {
        kind = Kind(rawValue: raw.int(1) ?? 0) ?? .linear; angle = raw.double(2) ?? 0; length = raw.double(3) ?? 1
        stops = raw.messages(4).map { Stop($0.message(1).map(ProColor.init(raw:)) ?? .black, $0.double(2) ?? 0, blend: $0.double(3) ?? 0.5) }
        // Many files store no positions at all: the stops are then spread evenly.
        if stops.count > 1, Set(stops.map(\.position)).count == 1 { for i in stops.indices { stops[i].position = Double(i) / Double(stops.count - 1) } }
    }
    public func raw(over old: WireMessage?) -> WireMessage {
        var m = old ?? WireMessage()
        guard old == nil || ProGradient(raw: m) != self else { return m }
        m.setNonZero(1, kind.rawValue); m.setNonZero(2, angle); m.set(3, double: length)
        let had = m.messages(4)
        m.set(4, messages: stops.enumerated().map { i, s in
            var r = had.indices.contains(i) ? had[i] : WireMessage()
            r.set(1, message: s.color.raw); r.setNonZero(2, s.position); r.set(3, double: s.blend)
            return r
        })
        return m
    }
}

public enum ProShape: Hashable, Sendable {
    case rectangle, ellipse, triangle, rightTriangle, rhombus, custom
    case star(points: Int, inner: Double), polygon(sides: Int)
    /// Corner of the arrow head: how far along it starts, and how far down the shaft begins, both 0…1.
    case arrow(x: Double, y: Double), doubleArrow(x: Double, y: Double)
    /// Corner radius as a part of the shorter side, 0…0.5.
    case rounded(Double)

    public var code: Int {
        switch self {
        case .rectangle: 1; case .ellipse: 2; case .triangle: 3; case .rightTriangle: 4; case .rhombus: 5; case .star: 6
        case .polygon: 7; case .custom: 8; case .arrow: 9; case .doubleArrow: 10; case .rounded: 11
        }
    }
    init(raw m: WireMessage?) {
        switch m?.int(1) ?? 1 {
        case 2: self = .ellipse
        case 3: self = .triangle
        case 4: self = .rightTriangle
        case 5: self = .rhombus
        case 6: self = .star(points: max(3, m?.message(4)?.int(2) ?? 5), inner: m?.message(4)?.double(1) ?? 0.4)
        case 7: self = .polygon(sides: max(3, m?.message(3)?.int(1) ?? 6))
        case 8: self = .custom
        case 9: self = .arrow(x: m?.at(5, 1)?.double(1) ?? 0.6, y: m?.at(5, 1)?.double(2) ?? 0.25)
        case 10: self = .doubleArrow(x: m?.at(5, 1)?.double(1) ?? 0.75, y: m?.at(5, 1)?.double(2) ?? 0.25)
        case 11: self = .rounded(m?.message(2)?.double(1) ?? 0.2)
        default: self = .rectangle
        }
    }
    func write(_ m: inout WireMessage) {
        m.set(1, int: code)
        for n in 2...5 { m.set(n, nil) }
        switch self {
        case .rounded(let r): m.edit([2]) { $0.set(1, double: r) }
        case .polygon(let n): m.edit([3]) { $0.set(1, int: n) }
        case .star(let n, let r): m.edit([4]) { $0.set(1, double: r); $0.set(2, int: n) }
        case .arrow(let x, let y), .doubleArrow(let x, let y): m.edit([5, 1]) { $0.set(1, double: x); $0.set(2, double: y) }
        default: break
        }
    }
    /// Outline in unit space for a box of this size; nil for a custom path, which only exists as points.
    public func points(width: Double, height: Double) -> [ProPathPoint]? {
        func line(_ p: [(Double, Double)]) -> [ProPathPoint] { p.map { ProPathPoint(x: $0.0, y: $0.1, inX: $0.0, inY: $0.1, outX: $0.0, outY: $0.1) } }
        func ring(_ n: Int, _ radius: (Int) -> Double) -> [ProPathPoint] {
            var p = (0..<n).map { i -> (Double, Double) in let a = -Double.pi / 2 + 2 * .pi * Double(i) / Double(n); return (cos(a) * radius(i), sin(a) * radius(i)) }
            // Fill the box exactly, so handles and snapping match what is visible.
            let x0 = p.map(\.0).min()!, x1 = p.map(\.0).max()!, y0 = p.map(\.1).min()!, y1 = p.map(\.1).max()!
            p = p.map { (($0.0 - x0) / (x1 - x0), ($0.1 - y0) / (y1 - y0)) }
            return line(p)
        }
        let c = 0.5 * (1 - 0.5522847498)
        switch self {
        case .custom: return nil
        case .rectangle: return line([(0, 0), (1, 0), (1, 1), (0, 1)])
        case .triangle: return line([(0.5, 0), (1, 1), (0, 1)])
        case .rightTriangle: return line([(0, 0), (1, 1), (0, 1)])
        case .rhombus: return line([(0.5, 0), (1, 0.5), (0.5, 1), (0, 0.5)])
        case .ellipse:
            return [ProPathPoint(x: 0.5, y: 0, inX: c, inY: 0, outX: 1 - c, outY: 0), ProPathPoint(x: 1, y: 0.5, inX: 1, inY: c, outX: 1, outY: 1 - c),
                    ProPathPoint(x: 0.5, y: 1, inX: 1 - c, inY: 1, outX: c, outY: 1), ProPathPoint(x: 0, y: 0.5, inX: 0, inY: 1 - c, outX: 0, outY: c)]
        case .polygon(let n): return ring(max(3, n)) { _ in 1 }
        case .star(let n, let inner): return ring(max(3, n) * 2) { $0 % 2 == 0 ? 1 : max(0.02, inner) }
        case .arrow(let x, let y): return line([(0, y), (x, y), (x, 0), (1, 0.5), (x, 1), (x, 1 - y), (0, 1 - y)])
        case .doubleArrow(let x, let y): return line([(0, 0.5), (1 - x, 0), (1 - x, y), (x, y), (x, 0), (1, 0.5), (x, 1), (x, 1 - y), (1 - x, 1 - y), (1 - x, 1)])
        case .rounded(let r):
            let d = min(0.5, max(0, r)) * min(width, height), x = d / max(width, 0.001), y = d / max(height, 0.001), k = 1 - 0.5522847498
            func p(_ px: Double, _ py: Double, _ ix: Double, _ iy: Double, _ ox: Double, _ oy: Double) -> ProPathPoint { ProPathPoint(x: px, y: py, inX: ix, inY: iy, outX: ox, outY: oy) }
            return [p(x, 0, x * k, 0, x, 0), p(1 - x, 0, 1 - x, 0, 1 - x * k, 0), p(1, y, 1, y * k, 1, y), p(1, 1 - y, 1, 1 - y, 1, 1 - y * k),
                    p(1 - x, 1, 1 - x * k, 1, 1 - x, 1), p(x, 1, x, 1, x * k, 1), p(0, 1 - y, 0, 1 - y * k, 0, 1 - y), p(0, y, 0, y, 0, y * k)]
        }
    }
}

public struct ProFeather: Hashable, Sendable {
    public enum Style: Int, Sendable, CaseIterable { case inside = 0, center = 1, outside = 2 }
    /// Radius as a part of half the shorter side, 0…1.
    public var isEnabled: Bool, style: Style, radius: Double
    public init(isEnabled: Bool = false, style: Style = .inside, radius: Double = 0.05) { self.isEnabled = isEnabled; self.style = style; self.radius = radius }
}
/// Shows the fill only behind the lines of text.
public struct ProLineBackground: Hashable, Sendable {
    public enum Style: Int, Sendable, CaseIterable { case fullWidth = 0, lineWidth = 1, longestLine = 2 }
    public var isEnabled = false, style = Style.fullWidth, addedWidth = 0.0, addedHeight = 0.0, shiftX = 0.0, shiftY = 0.0
    public init() {}
}
public struct ProScroller: Hashable, Sendable {
    public enum Direction: Int, Sendable, CaseIterable { case left = 0, right = 1, up = 2, down = 3 }
    /// `gap` is a part of the slide's width (or height) left empty between repeats; fades are parts of the box.
    public var isEnabled = false, rate = 0.5, repeats = true, gap = 100.0 / 1920, direction = Direction.left, startsOffScreen = false, fadeStart = 0.0, fadeEnd = 0.0
    public init() {}
}
public struct ProBuild: Hashable, Sendable {
    public enum Start: Int, Sendable, CaseIterable { case onClick = 0, withPrevious = 1, afterPrevious = 2, withSlide = 3 }
    public var id: String, start: Start, delay: Double, transition: Core.Transition
    public init(id: String = newProID(), start: Start = .onClick, delay: Double = 0, transition: Core.Transition = .init(.dissolve, duration: 0.6)) {
        self.id = id; self.start = start; self.delay = delay; self.transition = transition
    }
    init(raw m: WireMessage) {
        self.init(id: m.message(1)?.string(1) ?? "", start: Start(rawValue: m.int(3) ?? 0) ?? .onClick, delay: m.double(4) ?? 0, transition: m.message(5).map(Core.Transition.init(raw:)) ?? .init(.cut, duration: 0))
    }
    func raw(over old: WireMessage?, element: String) -> WireMessage {
        var m = old ?? WireMessage()
        m.set(1, message: .identifier(id)); m.set(2, message: .identifier(element)); m.setNonZero(3, start.rawValue); m.setNonZero(4, delay)
        m.set(5, message: transition.raw(over: m.message(5)))
        return m
    }
}
public struct ProGuide: Hashable, Sendable, Identifiable {
    public var id: String, isVertical: Bool, position: Double
    public init(id: String = newProID(), isVertical: Bool, position: Double) { self.id = id; self.isVertical = isVertical; self.position = position }
}

/// When an object is shown while on air.
public struct ProVisibility: Hashable, Sendable {
    public enum Mode: Int, Sendable, CaseIterable { case all = 0, any = 1, none = 2 }
    public enum Playing: Int, Sendable, CaseIterable { case hasTimeLeft = 0, hasEnded = 1, isRunning = 2, isStopped = 3, isLooping = 4, isNotLooping = 5 }
    public enum Condition: Hashable, Sendable {
        case element(id: String, name: String, hasText: Bool), timer(id: String, name: String, Playing), video(Playing), audio(Playing), recording(Bool), videoInput(index: Int, Bool)
        /// A condition written by a newer program; kept as it is.
        case other(Data)
    }
    public var mode = Mode.all, conditions: [Condition] = []
    public init() {}
    init(raw m: WireMessage) {
        mode = Mode(rawValue: m.int(1) ?? 0) ?? .all
        conditions = m.messages(2).map { c in
            guard let f = c.fields.first, let v = c.message(f.number) else { return .other(c.encoded()) }
            switch f.number {
            case 1: return .element(id: v.message(1)?.string(1) ?? "", name: v.string(2) ?? "", hasText: v.int(3) ?? 0 == 0)
            case 2: return .timer(id: v.message(1)?.string(1) ?? "", name: v.string(2) ?? "", Playing(rawValue: v.int(3) ?? 0) ?? .hasTimeLeft)
            case 3: return .video(Playing(rawValue: v.int(1) ?? 0) ?? .hasTimeLeft)
            case 4: return .recording(v.int(1) ?? 0 == 0)
            case 5: return .videoInput(index: v.int(1) ?? 0, v.int(2) ?? 0 == 0)
            case 6: return .audio(Playing(rawValue: v.int(1) ?? 0) ?? .hasTimeLeft)
            default: return .other(c.encoded())
            }
        }
    }
    var raw: WireMessage {
        var m = WireMessage(); m.setNonZero(1, mode.rawValue)
        m.set(2, messages: conditions.map { c in
            var o = WireMessage(), v = WireMessage(), n = 1
            switch c {
            case .element(let id, let name, let has): v.set(1, message: .identifier(id)); v.set(2, string: name); v.setNonZero(3, has ? 0 : 1)
            case .timer(let id, let name, let p): n = 2; v.set(1, message: .identifier(id)); v.set(2, string: name); v.setNonZero(3, p.rawValue)
            case .video(let p): n = 3; v.setNonZero(1, p.rawValue)
            case .recording(let on): n = 4; v.setNonZero(1, on ? 0 : 1)
            case .videoInput(let i, let on): n = 5; v.setNonZero(1, i); v.setNonZero(2, on ? 0 : 1)
            case .audio(let p): n = 6; v.setNonZero(1, p.rawValue)
            case .other(let d): return (try? WireMessage(data: d)) ?? o
            }
            o.set(n, message: v)
            return o
        })
        return m
    }
}

// MARK: Transitions
public extension Core.Transition {
    /// Identifiers other programs use for the same movement.
    private static let effects: [(kind: Kind, id: String, name: String, category: String, direction: Int?)] = [
        (.cut, "AB29D07B-E9E2-4E0A-93BD-AD3EA58120FA", "Cut", "None", nil), (.dissolve, "EC52A828-AD85-4602-B70C-1DEE7C904DB6", "Dissolve", "Dissolves", nil),
        (.fadeThroughBlack, "01E95287-E84D-4638-9E28-18C8735ABE47", "Fade Black", "Dissolves", nil), (.wipe, "7084A71F-C12C-4EEA-8D90-A2D30FB0B256", "Wipe", "Wipes", 8),
        (.slideLeft, pushID, "Push", "Movements", 8), (.slideRight, pushID, "Push", "Movements", 32), (.slideUp, pushID, "Push", "Movements", 2), (.slideDown, pushID, "Push", "Movements", 128),
        (.zoom, "928B442C-4912-42F6-B526-60921E0F0D40", "Zoom In", "Blurs", 16)]
    private static let pushID = "B400F82E-CF9D-4700-89FD-F3889DAA06C5"

    /// Reads a stored transition. Movements this app does not have become a dissolve of the same length.
    init(raw m: WireMessage) {
        let id = m.message(3)?.string(4) ?? "", way = m.at(3)?.messages(7).lazy.compactMap { $0.message(6)?.int(1) }.first
        let same = Self.effects.filter { $0.id == id }
        let kind = (same.first { $0.direction == way } ?? same.first)?.kind ?? (m.has(3) ? .dissolve : .cut)
        self.init(kind, duration: kind == .cut ? 0 : m.double(1) ?? 0.6)
    }
    /// Keeps the stored effect when only the length changed, so unfamiliar effects and their settings survive.
    func raw(over old: WireMessage?) -> WireMessage {
        var m = old ?? WireMessage()
        if let old, Self(raw: old) == self { return old }
        if old == nil || Self(raw: m).kind != kind, let e = Self.effects.first(where: { $0.kind == kind }) {
            m.edit([3]) { f in
                f = WireMessage()
                f.set(1, message: .identifier(newProID())); f.set(2, bool: kind != .cut); f.set(3, string: e.name); f.set(4, string: e.id); f.set(5, string: e.name); f.set(6, string: e.category)
                if let d = e.direction {
                    var v = WireMessage(); v.set(1, string: "Direction"); v.set(2, string: "Direction of \(e.name)")
                    v.edit([6]) { $0.set(1, int: d); $0.set(2, int: 2); $0.set(3, int: e.name == "Push" ? 170 : e.name == "Wipe" ? 495 : 511) }
                    f.set(7, messages: [v])
                }
            }
        }
        m.set(1, double: kind == .cut ? nil : duration)
        return m
    }
}

// MARK: Object
public extension ProElement {
    private func value(_ path: Int...) -> WireMessage? { var m: WireMessage? = raw; for p in path { m = m?.message(p) }; return m }

    /// Every object carries a text blob, shapes too. This tells words that a theme restyles from plain shapes.
    var isTextBox: Bool {
        guard rtf != nil else { return false }
        return (raw.int(4) ?? 0) & 2 != 0 || !RichText.parse(rtf).string.isEmpty
    }
    var flippedHorizontally: Bool { get { (value(1)?.int(15) ?? 0) & 2 != 0 } set { setFlip(newValue, flippedVertically) } }
    var flippedVertically: Bool { get { (value(1)?.int(15) ?? 0) & 1 != 0 } set { setFlip(flippedHorizontally, newValue) } }
    private mutating func setFlip(_ h: Bool, _ v: Bool) { raw.edit([1]) { $0.setNonZero(15, (h ? 2 : 0) + (v ? 1 : 0)) } }
    var isAspectLocked: Bool { get { value(1)?.bool(7) ?? false } set { raw.edit([1]) { $0.set(7, bool: newValue) } } }

    var shape: ProShape { ProShape(raw: value(1, 8, 3)) }
    var isPathClosed: Bool { value(1, 8)?.bool(1) ?? true }
    /// Sets a ready-made shape and the outline that goes with it.
    mutating func setShape(_ s: ProShape) {
        guard let p = s.points(width: frame.width, height: frame.height) else { return }
        setPath(p, closed: true, shape: s)
    }
    mutating func setPath(_ points: [ProPathPoint], closed: Bool, shape: ProShape = .custom) {
        raw.edit([1, 8]) { m in
            let had = m.messages(2)
            m.set(1, bool: closed)
            m.set(2, messages: points.enumerated().map { i, p in
                var r = had.indices.contains(i) ? had[i] : WireMessage()
                for (n, x, y) in [(1, p.x, p.y), (2, p.inX, p.inY), (3, p.outX, p.outY)] { r.edit([n]) { $0.setNonZero(1, x); $0.setNonZero(2, y) } }
                r.set(4, bool: p.isCurved)
                return r
            })
            m.edit([3]) { shape.write(&$0) }
        }
    }
    /// Moves or resizes the object. Rounded corners keep their look, so their outline is worked out again.
    mutating func setFrame(_ f: ProRect) {
        let was = frame; frame = f
        if case .rounded = shape, was.width != f.width || was.height != f.height { setShape(shape) }
    }

    var fillGradient: ProGradient? {
        get { value(1, 9, 2).map(ProGradient.init(raw:)) }
        set { raw.edit([1, 9]) { m in m.set(2, message: newValue.map { $0.raw(over: m.message(2)) }); if newValue != nil { for n in [1, 3, 5] { m.set(n, nil) } } } }
    }
    /// A fill has exactly one kind; these remove the others, unlike the plain setters.
    mutating func fill(with c: ProColor) { fillColor = c; raw.edit([1, 9]) { $0.set(2, nil); $0.set(5, nil) } }
    mutating func fill(with m: ProMedia) { fillMedia = m; raw.edit([1, 9]) { $0.set(2, nil); $0.set(5, nil) } }

    var strokeStyle: Int { get { value(1, 10)?.int(1) ?? 0 } set { raw.edit([1, 10]) { $0.setNonZero(1, newValue); $0.set(4, nil) } } }
    /// Dash lengths for drawing, in slide units.
    var strokeDashes: [Double] {
        let own: [Double] = (value(1, 10)?.values(4) ?? []).compactMap { v in if case .fixed64(let b) = v { return Double(bitPattern: b) }; return nil }, w = max(strokeWidth, 0.5)
        if own.count > 1, own.reduce(0, +) > 0 { return own.map { $0 * w } }
        switch strokeStyle { case 1: return [w, w]; case 2: return [w * 3, w * 2]; case 3: return [w * 6, w * 3]; default: return [] }
    }
    var feather: ProFeather {
        get { let m = value(1, 12); return ProFeather(isEnabled: m?.bool(3) ?? false, style: .init(rawValue: m?.int(1) ?? 0) ?? .inside, radius: m?.double(2) ?? 0) }
        set { raw.edit([1, 12]) { $0.setNonZero(1, newValue.style.rawValue); $0.set(2, double: newValue.radius); $0.set(3, bool: newValue.isEnabled) } }
    }
    var lineBackground: ProLineBackground {
        get {
            var b = ProLineBackground(); guard let m = value(1, 14) else { return b }
            b.isEnabled = m.bool(1); b.addedHeight = m.double(2) ?? 0; b.shiftY = m.double(3) ?? 0; b.style = .init(rawValue: m.int(4) ?? 0) ?? .fullWidth; b.addedWidth = m.double(5) ?? 0; b.shiftX = m.double(6) ?? 0
            return b
        }
        set { raw.edit([1, 14]) { $0.set(1, bool: newValue.isEnabled); $0.setNonZero(2, newValue.addedHeight); $0.setNonZero(3, newValue.shiftY); $0.setNonZero(4, newValue.style.rawValue); $0.setNonZero(5, newValue.addedWidth); $0.setNonZero(6, newValue.shiftX) } }
    }
    var margins: ProInsets {
        get { let m = value(1, 13, 8); return ProInsets(left: m?.double(1) ?? 0, right: m?.double(2) ?? 0, top: m?.double(3) ?? 0, bottom: m?.double(4) ?? 0) }
        set { raw.edit([1, 13, 8]) { $0.setNonZero(1, newValue.left); $0.setNonZero(2, newValue.right); $0.setNonZero(3, newValue.top); $0.setNonZero(4, newValue.bottom) } }
    }
    /// What replaces line breaks when `lineTransform` is `.replaceReturns`.
    var lineDelimiter: String { get { value(1, 13)?.string(11) ?? " " } set { raw.edit([1, 13]) { $0.set(11, string: newValue) } } }
    var scroller: ProScroller {
        get {
            var s = ProScroller(); guard let m = raw.message(9) else { return s }
            s.isEnabled = m.bool(1); s.rate = m.double(2) ?? 0; s.repeats = m.bool(3); s.gap = m.double(4) ?? 0; s.direction = .init(rawValue: m.int(5) ?? 0) ?? .left
            s.startsOffScreen = m.bool(6); s.fadeStart = m.double(7) ?? 0; s.fadeEnd = m.double(8) ?? 0
            return s
        }
        set { raw.edit([9]) { $0.set(1, bool: newValue.isEnabled); $0.setNonZero(2, newValue.rate); $0.set(3, bool: newValue.repeats); $0.setNonZero(4, newValue.gap); $0.setNonZero(5, newValue.direction.rawValue); $0.set(6, bool: newValue.startsOffScreen); $0.setNonZero(7, newValue.fadeStart); $0.setNonZero(8, newValue.fadeEnd) } }
    }
    var buildIn: ProBuild? { get { raw.message(2).map(ProBuild.init(raw:)) } set { raw.set(2, message: newValue.map { $0.raw(over: raw.message(2), element: id) }) } }
    var buildOut: ProBuild? { get { raw.message(3).map(ProBuild.init(raw:)) } set { raw.set(3, message: newValue.map { $0.raw(over: raw.message(3), element: id) }) } }

    /// The live source of the text, if any: a message with a single field whose number tells the kind (see `LiveValues.string`).
    var textLink: WireMessage? {
        get { raw.messages(6).first { ($0.fields.first?.number ?? 9) != 9 } }
        set {
            var links = raw.messages(6); let i = links.firstIndex { ($0.fields.first?.number ?? 9) != 9 }
            if let i { if let newValue { links[i] = newValue } else { links.remove(at: i) } } else if let newValue { links.insert(newValue, at: 0) }
            raw.set(6, messages: links)
        }
    }
    /// The name of the timer the text counts along with, if it does.
    var linkedTimer: String? { raw.has(6) ? textLink?.message(3).map { $0.string(2) ?? "" } : nil }
    var visibility: ProVisibility? {
        get { raw.messages(6).first { $0.has(9) }?.message(9).map(ProVisibility.init(raw:)) }
        set {
            guard newValue != visibility else { return }
            var links = raw.messages(6); links.removeAll { $0.has(9) }
            if let newValue { var l = WireMessage(); l.set(9, message: newValue.raw); links.append(l) }
            raw.set(6, messages: links)
        }
    }
}
public extension ProPathPoint { var isCurved: Bool { inX != x || inY != y || outX != x || outY != y } }

// MARK: Slide
public extension ProSlide {
    /// Identifiers of builds, in the order they run.
    var buildOrder: [String] {
        get { raw.message(1)?.messages(2).compactMap { $0.string(1) } ?? [] }
        set { raw.edit([1]) { $0.set(2, messages: newValue.map(WireMessage.identifier)) } }
    }
    var guides: [ProGuide] {
        get { raw.message(1)?.messages(3).map { ProGuide(id: $0.message(1)?.string(1) ?? "", isVertical: $0.int(2) == 1, position: $0.double(3) ?? 0) } ?? [] }
        set { raw.edit([1]) { $0.set(3, messages: newValue.map { g in var m = WireMessage(); m.set(1, message: .identifier(g.id)); m.setNonZero(2, g.isVertical ? 1 : 0); m.setNonZero(3, g.position); return m }) } }
    }
    /// This slide's own transition; nil uses the presentation's. Slides of presentations only.
    var transition: Core.Transition? {
        get { raw.message(5).map(Core.Transition.init(raw:)) } set { raw.set(5, message: newValue.map { $0.raw(over: raw.message(5)) }) }
    }
}
public extension ProPresentation {
    var transition: Core.Transition? {
        get { raw.message(18).map(Core.Transition.init(raw:)) } set { raw.set(18, message: newValue.map { $0.raw(over: raw.message(18)) }) }
    }
}

// MARK: Pictures
public extension ProMedia {
    enum Scaling: Int, Sendable, CaseIterable { case fit = 0, fill = 1, stretch = 2, custom = 3 }
    private var part: Int { switch content { case .image: 5; case .video: 6; default: raw.has(7) ? 7 : raw.has(8) ? 8 : 5 } }
    private var drawing: WireMessage? { raw.at(part, 1) }
    private mutating func edit(_ f: (inout WireMessage) -> Void) { raw.edit([part, 1], f) }
    var scaling: Scaling { get { Scaling(rawValue: drawing?.int(1) ?? 0) ?? .fit } set { edit { $0.setNonZero(1, newValue.rawValue) } } }
    /// 0 centre, then clockwise from the top left corner.
    var alignment: Int { get { drawing?.int(2) ?? 0 } set { edit { $0.setNonZero(2, newValue) } } }
    var flippedHorizontally: Bool { get { drawing?.bool(3) ?? false } set { edit { $0.set(3, bool: newValue) } } }
    var flippedVertically: Bool { get { drawing?.bool(4) ?? false } set { edit { $0.set(4, bool: newValue) } } }
    /// Fills the empty edges of a fitted picture with a blurred copy of it.
    var blursEdges: Bool { get { drawing?.bool(16) ?? false } set { edit { $0.set(16, bool: newValue) } } }
    var turns: Int { get { drawing?.int(10) ?? 0 } set { edit { $0.setNonZero(10, newValue) } } }
    /// Parts of the picture cut off at each side, 0…1; nil when cropping is off.
    var crop: ProInsets? {
        get { guard let d = drawing, d.bool(13), let i = d.message(14) else { return nil }; return ProInsets(left: i.double(1) ?? 0, right: i.double(2) ?? 0, top: i.double(3) ?? 0, bottom: i.double(4) ?? 0) }
        set { edit { d in d.set(13, bool: newValue != nil); if let n = newValue { d.edit([14]) { $0.setNonZero(1, n.left); $0.setNonZero(2, n.right); $0.setNonZero(3, n.top); $0.setNonZero(4, n.bottom) } } } }
    }
}

public extension ProSlide {
    /// Boxes whose words can be typed over in place, from top to bottom. Words that come from elsewhere, such as a clock, are left out.
    var wordBoxes: [ProElement] { elements.filter { $0.isTextBox && !$0.isHidden && !$0.isLocked && $0.textLink == nil }.sorted { ($0.frame.y, $0.frame.x) < ($1.frame.y, $1.frame.x) } }
}
