import Foundation
import ProFormat

// What a slide does besides being shown: its label, hot key, auto-advance and actions, stored in the fields ProPresenter
// uses. Field numbers come from the public MIT-licensed schema and were compared with copies of real files.

/// Type names for drags between modules. Files are dragged as plain file URLs.
public enum DragKind {
    /// JSON `Command`, `MediaItem`, and slides on their way inside ShowUI.
    public static let command = "app.amvon.command", mediaItem = "app.amvon.media-item", slides = "app.amvon.slides"
}

/// A reference to something kept outside the presentation: identifier plus name, because either may be all that still matches.
public struct ProReference: Hashable, Sendable {
    public var id, name: String
    public init(id: String, name: String) { self.id = id; self.name = name }
    init(_ m: WireMessage?) { id = m?.message(1)?.string(1) ?? ""; name = m?.string(2) ?? "" }
    var raw: WireMessage { var m = WireMessage(); m.edit([1]) { $0.set(1, string: id) }; m.set(2, string: name); return m }
    /// The entry with this identifier, otherwise the first one with this name.
    public func find<T>(in list: [T], id key: (T) -> String, name: (T) -> String) -> T? {
        list.first { key($0).caseInsensitiveCompare(id) == .orderedSame } ?? (self.name.isEmpty ? nil : list.first { name($0) == self.name })
    }
}
public struct ProLabel: Hashable, Sendable {
    public var text: String; public var color: ProColor?
    public init(_ text: String, color: ProColor? = nil) { self.text = text; self.color = color }
}
/// What happens by itself some time after a slide was shown.
public struct ProAdvance: Hashable, Sendable {
    public enum Target: Int, Sendable { case next = 1, first = 4 }
    public var target: Target; public var seconds: Double
    public init(_ target: Target = .next, after seconds: Double) { self.target = target; self.seconds = seconds }
}
/// Physical keys as numbered in `.pro` files: 1…26 = A…Z, 27…36 = 0…9.
public enum ProKey {
    public static func name(_ code: Int) -> String? {
        switch code { case 1...26: String(UnicodeScalar(UInt8(64 + code))); case 27...36: String(code - 27); default: nil }
    }
    public static func code(_ name: String) -> Int? {
        guard name.count == 1, let c = name.uppercased().unicodeScalars.first?.value else { return nil }
        switch c { case 65...90: return Int(c) - 64; case 48...57: return Int(c) - 21; default: return nil }
    }
}

public extension ProCue {
    var label: ProLabel? {
        get { actions.first { $0.kind == .slide }?.label }
        set { var a = actions; guard let i = a.firstIndex(where: { $0.kind == .slide }) else { return }; a[i].label = newValue; actions = a }
    }
    var hotKey: Int? {
        get { raw.message(8)?.int(1).flatMap { $0 == 0 ? nil : $0 } }
        set { if newValue == nil, !raw.has(8) { return }; raw.edit([8]) { $0.set(1, int: newValue) } }
    }
    var advance: ProAdvance? {
        get {
            guard raw.int(5) == 3, let t = ProAdvance.Target(rawValue: raw.int(3) ?? 0) else { return nil }
            return ProAdvance(t, after: raw.double(13) ?? 0)
        }
        set {
            guard newValue != advance else { return }
            raw.set(3, int: newValue?.target.rawValue); raw.set(4, nil); raw.set(5, int: newValue == nil ? 1 : 3); raw.set(13, double: newValue?.seconds)
        }
    }
}

public extension ProAction {
    var label: ProLabel? {
        get { raw.message(3).map { ProLabel($0.string(2) ?? "", color: $0.message(3).map(ProColor.init(raw:))) } }
        set { raw.set(3, message: newValue.map { l in var m = WireMessage(); m.set(2, string: l.text); m.set(3, message: l.color?.raw); return m }) }
    }
    /// A stored transition counts when its effect is switched on. A cut is always stored as switched off, and counts too.
    static func setsTransition(_ record: WireMessage?) -> Bool {
        guard let effect = record?.message(3) else { return false }
        return effect.bool(2) || effect.string(4)?.uppercased() == "AB29D07B-E9E2-4E0A-93BD-AD3EA58120FA"
    }
    /// What a look, timer, prop, message, macro or clear group action points at.
    var reference: ProReference? {
        let path: [Int]? = switch kind { case .look: [37, 1]; case .timer: [25, 4]; case .prop: [28, 3]; case .message: [30, 1]; case .macro: [40, 1]; case .clearGroup: [41, 1]; default: nil }
        guard let path, let m = raw.message(path[0])?.message(path[1]) else { return nil }
        return ProReference(m)
    }
    /// A song from another computer brings its timer along: the action stores what the timer counts, so it can be made here.
    @MainActor func addMissingTimer(to ws: Workspace) {
        guard kind == .timer, let r = reference, !r.name.isEmpty, r.find(in: ws.timers.items, id: \.id.uuidString, name: \.name) == nil,
              let c = raw.message(25)?.message(10), let k = TimerSpec.Kind(proConfiguration: c) else { return }
        var t = TimerSpec(name: r.name, kind: k); t.id = UUID(uuidString: r.id) ?? t.id; t.allowsOverrun = c.bool(4)
        ws.timers.items.append(t)
    }
    /// The commands this action stands for, in order. Empty when what it refers to does not exist here or has no counterpart.
    @MainActor func commands(in context: AppContext) -> [Command] {
        let ws = context.workspace
        switch kind {
        case .macro: return reference.map { [.macro(id: $0.id, name: $0.name)] } ?? []
        case .media:
            guard let m = media, var item = context.mediaItem(m) else { return [] }
            item.isForeground = raw.message(20)?.int(10) == 1
            let kind = m.content == .audio ? 4 : m.content == .video ? 6 : 5, at = m.content == .audio ? (0, 1, 2) : (1, 2, 3)
            if let d = m.raw.at(kind, at.0) { item.scaling = d.bool(16) ? .fitWithBlur : [1: .fill, 2: .stretch][d.int(1) ?? 0] ?? .fit }
            if m.content != .image {
                item.volume = m.raw.at(kind, at.1)?.double(1) ?? 1
                let t = m.raw.at(kind, at.2)
                item.playback = (t?.int(12) ?? 0) == 0 ? .stop : .loop
                item.inPoint = t?.double(2) ?? 0
                if let end = t?.double(3), end > item.inPoint, abs(end - (raw.double(8) ?? 0)) > 0.05 { item.outPoint = end }
            }
            return [item.kind == .audio ? .audio(item) : .media(item)]
        case .clear:
            let layer = raw.message(26)?.int(2) ?? 0
            if raw.message(26)?.int(4) == 1 { return [.clear(.announcements)] }
            switch layer { case 0: return [.clearAll]; case 1, 8: return [.clear(.audio)]; case 2: return [.clear(.media)]; case 3: return [.clear(.videoInput)]
            case 4: return [.clear(.props)]; case 5: return [.clear(.slide)]; case 7: return [.clear(.timers)]; default: return [] }
        case .clearGroup: return reference?.find(in: ws.clearGroups.items, id: \.id.uuidString, name: \.name).map { [.clearGroup($0.id)] } ?? []
        case .look: return reference?.find(in: ws.looks.items, id: \.id.uuidString, name: \.name).map { [.look($0.id)] } ?? []
        case .timer:
            guard let t = reference?.find(in: ws.timers.items, id: \.id.uuidString, name: \.name) else { return [] }
            if raw.message(25)?.int(2) == 5 { return [.adjustTimer(t.id, by: raw.message(25)?.double(11) ?? 0)] }
            let steps: [Command.TimerCommand] = switch raw.message(25)?.int(2) ?? 0 { case 0: [.start]; case 1: [.stop]; case 2: [.reset]; case 3: [.reset, .start]; case 4: [.stop, .reset]; default: [] }
            return steps.map { .timer(t.id, $0) }
        case .prop: return reference?.find(in: ws.props.items, id: \.id.uuidString, name: \.name).map { [.prop($0.id, on: raw.message(28)?.has(5) != true)] } ?? []
        case .stage:
            return stageAssignments.compactMap { a in
                guard let screen = ProReference(id: a.screenID, name: a.screenName).find(in: ws.screens.items.filter(\.isStage), id: \.id.uuidString, name: \.name),
                      let layout = ProReference(id: a.layoutID, name: a.layoutName).find(in: ws.stageLayouts.items, id: \.id.uuidString, name: \.name) else { return nil }
                return .stageLayout(screen: screen.id, layout: layout.id)
            }
        default: return []
        }
    }
    /// The action that makes a slide run `command`, or nil when the format has no action for it.
    @MainActor init?(_ command: Command, in context: AppContext) {
        let ws = context.workspace
        func make(_ kind: Kind, _ path: [Int], _ r: ProReference) -> ProAction {
            var a = ProAction(kind: kind, name: r.name); a.raw.edit(path) { $0 = r.raw }; return a
        }
        func ref<T>(_ list: [T], _ id: UUID, _ key: (T) -> UUID, _ name: (T) -> String) -> ProReference? { list.first { key($0) == id }.map { ProReference(id: id.uuidString, name: name($0)) } }
        switch command {
        case .macro(let id, let name): self = make(.macro, [40, 1], ProReference(id: id, name: ws.macros.items.first { $0.id == id }?.name ?? name))
        case .clearAll: self = ProAction(kind: .clear, name: "Clear all"); raw.set(26, message: WireMessage())
        case .clear(let layer):
            let target: Int? = switch layer { case .audio: 1; case .media: 2; case .videoInput: 3; case .props: 4; case .slide, .announcements: 5; case .timers: 7; case .mask: nil }
            guard let target else { return nil }
            self = ProAction(kind: .clear, name: "Clear \(layer == .videoInput ? "video input" : layer == .timers ? "timers" : layer.rawValue)")
            raw.edit([26]) { $0.set(2, int: target); if layer == .announcements { $0.set(4, int: 1) } }
        case .clearGroup(let id): guard let r = ref(ws.clearGroups.items, id, \.id, \.name) else { return nil }; self = make(.clearGroup, [41, 1], r)
        case .look(let id): guard let r = ref(ws.looks.items, id, \.id, \.name) else { return nil }; self = make(.look, [37, 1], r)
        case .timer(let id, _), .adjustTimer(let id, _):
            guard let r = ref(ws.timers.items, id, \.id, \.name), let spec = ws.timers.items.first(where: { $0.id == id }) else { return nil }
            self = make(.timer, [25, 4], r)
            raw.edit([25]) { t in
                switch command {
                case .timer(_, let what): t.set(2, int: what == .start ? nil : what == .stop ? 1 : 2)
                case .adjustTimer(_, let by): t.set(2, int: 5); t.set(11, double: by)
                default: break
                }
                t.edit([10]) { c in
                    switch spec.kind {
                    case .countdown(let s): c.edit([1]) { $0.set(1, double: s) }
                    case .until(let s): c.edit([2]) { $0.set(1, double: s); $0.set(2, int: 2) }
                    case .elapsed(let from, let to): c.edit([3]) { $0.set(1, double: from == 0 ? nil : from); $0.set(2, double: to); $0.set(3, bool: to != nil) }
                    }
                    c.set(4, bool: spec.allowsOverrun)
                }
            }
        case .prop(let id, let on):
            guard let r = ref(ws.props.items, id, \.id, \.name) else { return nil }
            self = make(.prop, [28, 3], r); raw.edit([28]) { $0.set(on ? 4 : 5, message: WireMessage()) }
        case .stageLayout(let screen, let layout):
            guard let s = ref(ws.screens.items, screen, \.id, \.name), let l = ref(ws.stageLayouts.items, layout, \.id, \.name) else { return nil }
            self = ProAction(kind: .stage, name: l.name)
            raw.edit([27]) { $0.set(4, messages: [{ var m = WireMessage(); m.set(1, message: s.raw); m.set(2, message: l.raw); return m }()]) }
        case .media(let item), .audio(let item): guard item.kind != .input else { return nil }; self.init(media: item)
        default: return nil
        }
    }
    /// Starts a picture, video or sound together with the slide.
    init(media item: MediaItem, size: ProSize = .init(1920, 1080)) {
        self.init(kind: .media)
        var m = ProMedia(url: URL(fileURLWithPath: item.path), content: item.kind == .audio ? .audio : item.kind == .video ? .video : .image, size: size)
        let loops = item.playback == .loop && item.kind == .video, scale = [MediaScaling.fit: 0, .fill: 1, .stretch: 2, .fitWithBlur: 0][item.scaling] ?? 1
        switch item.kind {
        case .image: m.raw.edit([5, 1]) { $0.set(1, int: scale); $0.set(16, bool: item.scaling == .fitWithBlur) }
        case .video:
            m.raw.edit([6, 1]) { $0.set(1, int: scale); $0.set(16, bool: item.scaling == .fitWithBlur) }
            m.raw.edit([6, 2]) { $0.set(1, double: item.volume) }
            m.raw.edit([6, 3]) { $0.set(1, double: 1); $0.set(2, double: item.inPoint == 0 ? nil : item.inPoint); $0.set(3, double: item.outPoint); $0.set(12, int: loops ? 1 : nil) }
        default: m.raw.edit([4, 1]) { $0.set(1, double: item.volume) }; m.raw.edit([4, 2]) { $0.set(1, double: 1) }
        }
        media = m
        raw.edit([20]) { $0.set(item.kind == .audio ? 8 : item.kind == .video ? 7 : 6, message: WireMessage()); if item.isForeground { $0.set(10, int: 1) } }
    }
}
