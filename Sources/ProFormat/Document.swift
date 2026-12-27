import Foundation

// Typed, lossless views over a .pro document. Every type keeps its `raw` message; accessors patch single fields,
// so data this app does not understand survives a save. Field numbers were confirmed on real files (see SPEC.md 10a).

public struct ProColor: Codable, Hashable, Sendable {
    public var r, g, b, a: Double
    public init(_ r: Double, _ g: Double, _ b: Double, _ a: Double = 1) { (self.r, self.g, self.b, self.a) = (r, g, b, a) }
    public static let white = ProColor(1, 1, 1), black = ProColor(0, 0, 0)
    public init(raw m: WireMessage) { self.init(Double(m.float(1) ?? 0), Double(m.float(2) ?? 0), Double(m.float(3) ?? 0), Double(m.float(4) ?? 0)) }
    public var raw: WireMessage {
        var m = WireMessage()
        for (i, v) in [r, g, b, a].enumerated() where v != 0 { m.set(i + 1, float: Float(v)) }
        return m
    }
}

public protocol ProRecord: Equatable, Sendable {
    var raw: WireMessage { get set }
    init(raw: WireMessage)
}
extension WireMessage {
    static func uuid(_ id: String) -> WireMessage { var m = WireMessage(); m.set(1, string: id); return m }
}
public func newProID() -> String { UUID().uuidString }

// MARK: Presentation
public struct ProPresentation: Equatable, Sendable {
    /// Everything except groups, cues and arrangements, which live in the arrays below.
    public var raw: WireMessage
    public var groups: [ProGroup]
    public var cues: [ProCue]
    public var arrangements: [ProArrangement]

    public init(data: Data) throws {
        raw = try WireMessage(data: data)
        guard raw.has(2) || raw.has(13) else { throw WireError.badField }
        groups = raw.messages(12).map(ProGroup.init(raw:))
        cues = raw.messages(13).map(ProCue.init(raw:))
        arrangements = raw.messages(11).map(ProArrangement.init(raw:))
    }
    public init(name: String, size: ProSize = .init(1920, 1080)) {
        raw = WireMessage()
        raw.edit([1]) { $0.set(1, int: 1); $0.edit([2]) { $0.set(1, int: 26) }; $0.set(3, int: 1); $0.edit([4]) { $0.set(1, int: 21) } }
        raw.set(2, message: .uuid(newProID()))
        raw.set(3, string: name)
        raw.edit([8, 1]) { $0.set(4, float: 1) }
        raw.edit([9]) { $0.set(3, int: 1) }
        let cue = ProCue.blank(size: size)
        var group = ProGroup(name: "Verse 1", color: ProColor(0, 0.47, 0.8))
        group.cueIDs = [cue.id]
        groups = [group]; cues = [cue]; arrangements = []
    }
    public func encoded() -> Data {
        var m = raw
        // Write back only what changed, so an untouched document keeps its exact bytes.
        if m.messages(11) != arrangements.map(\.raw) { m.set(11, messages: arrangements.map(\.raw)) }
        if m.messages(12) != groups.map(\.raw) { m.set(12, messages: groups.map(\.raw)) }
        if m.messages(13) != cues.map(\.raw) { m.set(13, messages: cues.map(\.raw)) }
        return m.encoded()
    }
    public static func == (a: Self, b: Self) -> Bool {
        // `raw` may still hold the lists as they were loaded; the arrays are what counts.
        func rest(_ p: Self) -> [WireMessage.Field] { p.raw.fields.filter { !(11...13).contains($0.number) } }
        return a.groups == b.groups && a.cues == b.cues && a.arrangements == b.arrangements && rest(a) == rest(b)
    }
    public var id: String { get { raw.message(2)?.string(1) ?? "" } set { raw.set(2, message: .uuid(newValue)) } }
    public var name: String { get { raw.string(3) ?? "" } set { raw.set(3, string: newValue) } }
    public var selectedArrangementID: String? {
        get { raw.message(10)?.string(1) } set { raw.set(10, message: newValue.map(WireMessage.uuid)) }
    }
    public func cue(_ id: String) -> ProCue? { cues.first { $0.id.caseInsensitiveCompare(id) == .orderedSame } }

    /// Slides in running order: the arrangement if one is given, otherwise group order. File order of cues is meaningless.
    public func sequence(arrangement: String? = nil) -> [(group: ProGroup, cue: ProCue)] {
        let byID = Dictionary(cues.map { ($0.id.uppercased(), $0) }, uniquingKeysWith: { a, _ in a })
        let wanted = arrangement ?? selectedArrangementID
        let order: [ProGroup] = arrangements.first { $0.id == wanted }.map { a in
            a.groupIDs.compactMap { id in groups.first { $0.id.caseInsensitiveCompare(id) == .orderedSame } }
        } ?? groups
        return order.flatMap { g in g.cueIDs.compactMap { id in byID[id.uppercased()].map { (g, $0) } } }
    }
}

public struct ProGroup: ProRecord, Identifiable {
    public var raw: WireMessage
    public init(raw: WireMessage) { self.raw = raw }
    public init(name: String, color: ProColor) {
        raw = WireMessage()
        raw.edit([1]) { $0.set(1, message: .uuid(newProID())); $0.set(5, message: .uuid(newProID())) }
        self.name = name; self.color = color
    }
    public var id: String { get { raw.at(1, 1)?.string(1) ?? "" } set { raw.edit([1]) { $0.set(1, message: .uuid(newValue)) } } }
    public var name: String { get { raw.message(1)?.string(2) ?? "" } set { raw.edit([1]) { $0.set(2, string: newValue) } } }
    public var color: ProColor? {
        get { raw.at(1, 3).map(ProColor.init(raw:)) } set { raw.edit([1]) { $0.set(3, message: newValue?.raw) } }
    }
    /// Letter index of the hot key: 1 = A.
    public var hotKey: Int? { get { raw.at(1, 4)?.int(1) } set { raw.edit([1]) { m in m.edit([4]) { $0.set(1, int: newValue) } } } }
    public var cueIDs: [String] {
        get { raw.messages(2).compactMap { $0.string(1) } } set { raw.set(2, messages: newValue.map(WireMessage.uuid)) }
    }
}

public struct ProArrangement: ProRecord, Identifiable {
    public var raw: WireMessage
    public init(raw: WireMessage) { self.raw = raw }
    public init(name: String, groupIDs: [String]) {
        raw = WireMessage(); raw.set(1, message: .uuid(newProID())); self.name = name; self.groupIDs = groupIDs
    }
    public var id: String { raw.message(1)?.string(1) ?? "" }
    public var name: String { get { raw.string(2) ?? "" } set { raw.set(2, string: newValue) } }
    public var groupIDs: [String] {
        get { raw.messages(3).compactMap { $0.string(1) } } set { raw.set(3, messages: newValue.map(WireMessage.uuid)) }
    }
}

// MARK: Cue, actions
public struct ProCue: ProRecord, Identifiable {
    public var raw: WireMessage
    public init(raw: WireMessage) { self.raw = raw }
    public static func blank(size: ProSize) -> ProCue {
        var c = ProCue(raw: WireMessage())
        c.raw.set(1, message: .uuid(newProID())); c.raw.set(5, int: 1); c.raw.set(12, int: 1)
        var a = ProAction(kind: .slide)
        a.slide = ProSlide(size: size)
        c.actions = [a]
        return c
    }
    public var id: String { get { raw.message(1)?.string(1) ?? "" } set { raw.set(1, message: .uuid(newValue)) } }
    public var name: String { get { raw.string(2) ?? "" } set { raw.set(2, string: newValue) } }
    public var isEnabled: Bool { get { raw.bool(12) } set { raw.set(12, bool: newValue) } }
    public var actions: [ProAction] {
        get { raw.messages(10).map(ProAction.init(raw:)) } set { raw.set(10, messages: newValue.map(\.raw)) }
    }
    public var slide: ProSlide? {
        get { actions.lazy.compactMap(\.slide).first }
        set {
            var list = actions
            if let i = list.firstIndex(where: { $0.kind == .slide }) { list[i].slide = newValue }
            else if let newValue { var a = ProAction(kind: .slide); a.slide = newValue; list.insert(a, at: 0) }
            actions = list
        }
    }
}

public struct ProAction: ProRecord, Identifiable {
    /// Types without a case stay readable through `typeCode` and are preserved.
    public enum Kind: Int, Sendable { case stage = 1, media = 2, timer = 3, communication = 4, clear = 5, prop = 6, mask = 7, message = 8, slide = 11, look = 18, audioInput = 19, slideDestination = 22, macro = 23, clearGroup = 24 }
    public var raw: WireMessage
    public init(raw: WireMessage) { self.raw = raw }
    public init(kind: Kind, name: String = "") {
        raw = WireMessage(); raw.set(1, message: .uuid(newProID()))
        if !name.isEmpty { raw.set(2, string: name) }
        raw.set(6, int: 1); raw.set(9, int: kind.rawValue)
    }
    public var id: String { raw.message(1)?.string(1) ?? "" }
    public var name: String { get { raw.string(2) ?? "" } set { raw.set(2, string: newValue) } }
    public var isEnabled: Bool { get { raw.bool(6) } set { raw.set(6, bool: newValue) } }
    public var typeCode: Int { raw.int(9) ?? 0 }
    public var kind: Kind? { Kind(rawValue: typeCode) }
    public var slide: ProSlide? {
        get { typeCode == 11 ? raw.at(23, 2).map(ProSlide.init(raw:)) : nil }
        set { raw.edit([23]) { $0.set(2, message: newValue?.raw) } }
    }
    public var media: ProMedia? {
        get { typeCode == 2 ? raw.at(20, 5).map(ProMedia.init(raw:)) : nil }
        set { raw.edit([20]) { $0.set(5, message: newValue?.raw) } }
    }
    public var macro: (id: String, name: String)? {
        get { raw.at(40, 1).map { ($0.message(1)?.string(1) ?? "", $0.string(2) ?? "") } }
        set {
            guard let v = newValue else { raw.set(40, nil); return }
            raw.edit([40, 1]) { $0.set(1, message: .uuid(v.id)); $0.set(2, string: v.name) }
        }
    }
    /// Stage screen → layout assignments.
    public var stageAssignments: [(screenID: String, screenName: String, layoutID: String, layoutName: String)] {
        raw.message(27)?.messages(4).map {
            ($0.at(1, 1)?.string(1) ?? "", $0.message(1)?.string(2) ?? "", $0.at(2, 1)?.string(1) ?? "", $0.message(2)?.string(2) ?? "")
        } ?? []
    }
}

public struct ProMedia: ProRecord {
    public enum Content: Sendable { case audio, image, video, unknown }
    public var raw: WireMessage
    public init(raw: WireMessage) { self.raw = raw }
    public init(url: URL, content: Content, size: ProSize = .init(1920, 1080)) {
        raw = WireMessage(); raw.set(1, message: .uuid(newProID()))
        self.url = url
        raw.edit([3]) { $0.set(5, string: url.pathExtension); $0.set(6, int: 1) }
        let file = raw.message(2)
        switch content {
        case .audio: raw.edit([4, 3]) { $0.set(1, message: file) }
        case .image: raw.edit([5, 1, 5]) { $0.set(1, double: size.width); $0.set(2, double: size.height) }; raw.edit([5, 2]) { $0.set(1, message: file) }
        case .video: raw.edit([6, 1, 5]) { $0.set(1, double: size.width); $0.set(2, double: size.height) }; raw.edit([6, 5]) { $0.set(1, message: file) }
        case .unknown: break
        }
    }
    public var id: String { raw.message(1)?.string(1) ?? "" }
    public var content: Content { raw.has(4) ? .audio : raw.has(5) ? .image : raw.has(6) ? .video : .unknown }
    public var url: URL? {
        get { raw.message(2)?.string(1).flatMap { URL(string: $0) ?? URL(fileURLWithPath: $0) } }
        set { raw.edit([2]) { $0.set(1, string: newValue?.absoluteString); $0.set(3, int: 1) } }
    }
    /// Path relative to a known root, used to find files moved between computers.
    public var relativePath: String? { raw.at(2, 4)?.string(2) }
}

// MARK: Slide, elements
public struct ProSize: Codable, Hashable, Sendable {
    public var width, height: Double
    public init(_ w: Double, _ h: Double) { width = w; height = h }
}
public struct ProRect: Codable, Hashable, Sendable {
    public var x, y, width, height: Double
    public init(_ x: Double, _ y: Double, _ w: Double, _ h: Double) { (self.x, self.y, width, height) = (x, y, w, h) }
}

/// A slide as stored in a presentation (`raw.1` is the canvas) or in a theme.
public struct ProSlide: ProRecord {
    public var raw: WireMessage
    public init(raw: WireMessage) { self.raw = raw }
    public init(size: ProSize) {
        raw = WireMessage()
        raw.edit([1]) { $0.edit([5]) { $0.set(4, float: 1) }; $0.set(7, message: .uuid(newProID())) }
        self.size = size
    }
    public var id: String { get { raw.at(1, 7)?.string(1) ?? "" } set { raw.edit([1]) { $0.set(7, message: .uuid(newValue)) } } }
    public var size: ProSize {
        get { ProSize(raw.at(1, 6)?.double(1) ?? 1920, raw.at(1, 6)?.double(2) ?? 1080) }
        set { raw.edit([1, 6]) { $0.set(1, double: newValue.width); $0.set(2, double: newValue.height) } }
    }
    public var drawsBackground: Bool { get { raw.message(1)?.bool(4) ?? false } set { raw.edit([1]) { $0.set(4, bool: newValue) } } }
    public var background: ProColor {
        get { raw.at(1, 5).map(ProColor.init(raw:)) ?? .black } set { raw.edit([1]) { $0.set(5, message: newValue.raw) } }
    }
    /// Back to front.
    public var elements: [ProElement] {
        get { raw.message(1)?.messages(1).map(ProElement.init(raw:)) ?? [] }
        set { raw.edit([1]) { $0.set(1, messages: newValue.map(\.raw)) } }
    }
    public var notesRTF: Data? { get { raw.message(2)?.data(1) } set { raw.edit([2]) { $0.set(1, newValue.map { .bytes($0) }) } } }
}

public struct ProShadow: Hashable, Sendable {
    public var angle, offset, blur, opacity: Double; public var color: ProColor
    public init(angle: Double = 315, offset: Double = 5, blur: Double = 5, opacity: Double = 0.75, color: ProColor = .black) {
        (self.angle, self.offset, self.blur, self.opacity, self.color) = (angle, offset, blur, opacity, color)
    }
    init(_ m: WireMessage) {
        self.init(angle: m.double(2) ?? 0, offset: m.double(3) ?? 0, blur: m.double(4) ?? 0, opacity: m.double(6) ?? 0, color: m.message(5).map(ProColor.init(raw:)) ?? .black)
    }
    func write(_ m: inout WireMessage) {
        m.set(2, double: angle); m.set(3, double: offset); m.set(4, double: blur); m.set(5, message: color.raw); m.set(6, double: opacity)
    }
}

public struct ProPathPoint: Hashable, Sendable { public var x, y, inX, inY, outX, outY: Double
    public init(x: Double, y: Double, inX: Double, inY: Double, outX: Double, outY: Double) { (self.x, self.y, self.inX, self.inY, self.outX, self.outY) = (x, y, inX, inY, outX, outY) }
}

public struct ProElement: ProRecord, Identifiable {
    public enum VerticalAlignment: Int, Sendable, CaseIterable { case top = 0, middle = 1, bottom = 2 }
    public enum Capitalization: Int, Sendable, CaseIterable { case none = 0, allCaps = 1, smallCaps = 2, title = 3, start = 4 }
    public enum Scaling: Int, Sendable, CaseIterable { case none = 0, container = 1, fontDown = 2, fontUp = 3, fontBoth = 4 }
    public enum LineTransform: Int, Sendable, CaseIterable { case none = 0, singleLine = 1, wordPerLine = 2, characterPerLine = 3, replaceReturns = 4 }
    public enum Alignment: Int, Sendable, CaseIterable { case left = 0, right = 1, center = 2, justified = 3, natural = 4 }
    public var raw: WireMessage
    public init(raw: WireMessage) { self.raw = raw }
    public init(name: String, frame: ProRect, rtf: Data? = nil) {
        raw = WireMessage()
        raw.edit([1]) { g in
            g.set(1, message: .uuid(newProID())); g.set(5, double: 1)
            g.edit([8]) { p in
                p.set(1, int: 1)
                p.set(2, messages: [(0, 0), (1, 0), (1, 1), (0, 1)].map { x, y in
                    var pt = WireMessage()
                    for i in 1...3 { pt.edit([i]) { $0.set(1, double: x); $0.set(2, double: y) } }
                    return pt
                })
                p.edit([3]) { $0.set(1, int: 1) }
            }
            g.edit([9]) { $0.set(1, message: ProColor(0.2, 0.5, 0.9).raw) }
            g.edit([10]) { $0.set(2, double: 3); $0.set(3, message: ProColor.white.raw) }
            g.edit([11]) { ProShadow().write(&$0) }
            g.edit([12]) { $0.set(2, double: 0.05) }
        }
        self.name = name; self.frame = frame
        // Only text is marked as text: ProPresenter shows a "Text" hint inside anything else that carries the mark.
        if let rtf { raw.set(4, int: 3); self.rtf = rtf; verticalAlignment = .middle; raw.edit([1, 13]) { $0.set(9, int: 1) } }
    }
    private var g: WireMessage { raw.message(1) ?? WireMessage() }
    public var id: String { get { g.message(1)?.string(1) ?? "" } set { raw.edit([1]) { $0.set(1, message: .uuid(newValue)) } } }
    public var name: String { get { g.string(2) ?? "" } set { raw.edit([1]) { $0.set(2, string: newValue.isEmpty ? nil : newValue) } } }
    public var frame: ProRect {
        get { let b = g.message(3); return ProRect(b?.message(1)?.double(1) ?? 0, b?.message(1)?.double(2) ?? 0, b?.message(2)?.double(1) ?? 0, b?.message(2)?.double(2) ?? 0) }
        set { raw.edit([1, 3]) { b in
            b.edit([1]) { $0.set(1, double: newValue.x == 0 ? nil : newValue.x); $0.set(2, double: newValue.y == 0 ? nil : newValue.y) }
            b.edit([2]) { $0.set(1, double: newValue.width); $0.set(2, double: newValue.height) }
        } }
    }
    public var rotation: Double { get { g.double(4) ?? 0 } set { raw.edit([1]) { $0.set(4, double: newValue == 0 ? nil : newValue) } } }
    public var opacity: Double { get { g.double(5) ?? 0 } set { raw.edit([1]) { $0.set(5, double: newValue) } } }
    public var path: [ProPathPoint] {
        g.message(8)?.messages(2).map { p in
            func c(_ i: Int, _ j: Int) -> Double { p.message(i)?.double(j) ?? 0 }
            return ProPathPoint(x: c(1, 1), y: c(1, 2), inX: c(2, 1), inY: c(2, 2), outX: c(3, 1), outY: c(3, 2))
        } ?? []
    }
    public var fillEnabled: Bool { get { g.message(9)?.bool(4) ?? false } set { raw.edit([1, 9]) { $0.set(4, bool: newValue) } } }
    public var fillColor: ProColor? { get { g.at(9, 1).map(ProColor.init(raw:)) } set { raw.edit([1, 9]) { $0.set(1, message: newValue?.raw); if newValue != nil { $0.set(3, nil) } } } }
    public var fillMedia: ProMedia? { get { g.at(9, 3).map(ProMedia.init(raw:)) } set { raw.edit([1, 9]) { $0.set(3, message: newValue?.raw); if newValue != nil { $0.set(1, nil) } } } }
    public var strokeEnabled: Bool { get { g.message(10)?.bool(5) ?? false } set { raw.edit([1, 10]) { $0.set(5, bool: newValue) } } }
    public var strokeWidth: Double { get { g.message(10)?.double(2) ?? 0 } set { raw.edit([1, 10]) { $0.set(2, double: newValue) } } }
    public var strokeColor: ProColor { get { g.at(10, 3).map(ProColor.init(raw:)) ?? .white } set { raw.edit([1, 10]) { $0.set(3, message: newValue.raw) } } }
    public var shadowEnabled: Bool { get { g.message(11)?.bool(7) ?? false } set { raw.edit([1, 11]) { $0.set(7, bool: newValue) } } }
    public var shadow: ProShadow { get { ProShadow(g.message(11) ?? WireMessage()) } set { raw.edit([1, 11]) { newValue.write(&$0) } } }

    // Text
    public var rtf: Data? { get { g.message(13)?.data(5) } set { raw.edit([1, 13]) { $0.set(5, newValue.map { .bytes($0) }) } } }
    public var verticalAlignment: VerticalAlignment {
        get { VerticalAlignment(rawValue: g.message(13)?.int(6) ?? 0) ?? .top }
        set { raw.edit([1, 13]) { $0.set(6, int: newValue == .top ? nil : newValue.rawValue) } }
    }
    public var textScaling: Scaling { get { Scaling(rawValue: g.message(13)?.int(7) ?? 0) ?? .none } set { raw.edit([1, 13]) { $0.set(7, int: newValue == .none ? nil : newValue.rawValue) } } }
    /// The size words must not get smaller than when the box makes them smaller. ProPresenter has no such limit, so the number is a field of our own (50001), which it skips.
    public var smallestText: Double? { get { g.message(13)?.double(50001) } set { raw.edit([1, 13]) { $0.set(50001, double: newValue) } } }
    public var lineTransform: LineTransform { get { LineTransform(rawValue: g.message(13)?.int(10) ?? 0) ?? .none } set { raw.edit([1, 13]) { $0.set(10, int: newValue == .none ? nil : newValue.rawValue) } } }
    public var isHidden: Bool { get { g.bool(16) } set { raw.edit([1]) { $0.set(16, bool: newValue) } } }
    public var isLocked: Bool { get { g.bool(6) } set { raw.edit([1]) { $0.set(6, bool: newValue) } } }
    public var capitalization: Capitalization {
        get { Capitalization(rawValue: g.at(13, 3)?.int(2) ?? 0) ?? .none }
        set { raw.edit([1, 13, 3]) { $0.set(2, int: newValue == .none ? nil : newValue.rawValue) } }
    }
    public var alignment: Alignment? { get { g.at(13, 3, 6)?.int(1).flatMap(Alignment.init(rawValue:)) } set { raw.edit([1, 13, 3, 6]) { $0.set(1, int: newValue?.rawValue) } } }
    public var fontName: String? { get { g.at(13, 3, 1)?.string(1) } set { raw.edit([1, 13, 3, 1]) { $0.set(1, string: newValue) } } }
    public var fontSize: Double? { get { g.at(13, 3, 1)?.double(2) } set { raw.edit([1, 13, 3, 1]) { $0.set(2, double: newValue) } } }
    public var textColor: ProColor? { get { g.at(13, 3, 3).map(ProColor.init(raw:)) } set { raw.edit([1, 13, 3]) { $0.set(3, message: newValue?.raw) } } }
    public var textShadowEnabled: Bool { get { g.at(13, 4)?.bool(7) ?? false } set { raw.edit([1, 13, 4]) { $0.set(7, bool: newValue) } } }
    public var textShadow: ProShadow { get { ProShadow(g.at(13, 4) ?? WireMessage()) } set { raw.edit([1, 13, 4]) { newValue.write(&$0) } } }
}

// MARK: Theme file
public struct ProTheme: Equatable, Sendable {
    public struct Slide: Equatable, Sendable, Identifiable {
        public var raw: WireMessage
        public var name: String { get { raw.string(2) ?? "" } set { raw.set(2, string: newValue) } }
        public var slide: ProSlide { get { ProSlide(raw: raw) } set { raw.set(1, message: newValue.raw.message(1)) } }
        public var id: String { slide.id }
        public init(raw: WireMessage) { self.raw = raw }
    }
    public var raw: WireMessage
    public var slides: [Slide]
    public init(data: Data) throws { raw = try WireMessage(data: data); slides = raw.messages(3).map(Slide.init(raw:)) }
    public init() { raw = WireMessage(); slides = [] }
    public func encoded() -> Data { var m = raw; if m.messages(3) != slides.map(\.raw) { m.set(3, messages: slides.map(\.raw)) }; return m.encoded() }
}
