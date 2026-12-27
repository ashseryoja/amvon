import AppKit
import Core
import Render
import ProFormat

/// How a timer looks when it is shown over the slides by itself. All timers share it.
struct TimerLook: Codable, Hashable, Sendable {
    /// The slide the digits are drawn on. Nil is the look a new workspace starts with.
    var slide: Data?
    var transition = Core.Transition(.dissolve, duration: 0.3)
    init() {}
    enum CodingKeys: String, CodingKey { case slide, transition }
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        slide = try? c.decodeIfPresent(Data.self, forKey: .slide)
        transition = (try? c.decodeIfPresent(Core.Transition.self, forKey: .transition)) ?? transition
    }
}

/// The digits on that slide are an ordinary text whose timer has no name yet; showing a timer fills it in.
@MainActor enum TimerArt {
    private static var standards: [ProSize: ProSlide] = [:]
    /// Large white digits in the middle.
    static func standard(on size: ProSize) -> ProSlide {
        if let s = standards[size] { return s }
        var s = PropArt.text(sample, on: size), e = s.elements[0]; let k = size.height / 1080
        let w = (size.width * 0.7).rounded(), h = (size.height * 0.4).rounded()
        e.name = "Timer"; e.frame = ProRect(((size.width - w) / 2).rounded(), ((size.height - h) / 2).rounded(), w, h)
        PropArt.setFont(&e, size: (320 * k).rounded(), bold: true); link(&e, to: nil)
        s.elements = [e]; standards[size] = s
        return s
    }
    static let sample = "5:00"
    static func slide(_ look: TimerLook, on size: ProSize) -> ProSlide { look.slide.map(PropArt.slide) ?? standard(on: size) }

    static func isTimer(_ e: ProElement) -> Bool { e.raw.messages(6).contains { $0.has(3) } }
    private static func isOpen(_ e: ProElement) -> Bool { e.raw.messages(6).contains { m in m.message(3).map { ($0.message(1)?.string(1) ?? "").isEmpty && ($0.string(2) ?? "").isEmpty } ?? false } }
    private static func link(_ e: inout ProElement, to t: TimerSpec?) {
        var m = WireMessage()
        m.edit([3]) { x in if let t { x.edit([1]) { $0.set(1, string: t.id.uuidString) }; x.set(2, string: t.name) } }
        if t == nil { m.set(3, message: WireMessage()) }
        e.raw.set(6, messages: [m] + e.raw.messages(6).filter { $0.fields.first?.number == 9 })
    }
    /// The look with the digits of one timer.
    static func slide(_ look: TimerLook, for t: TimerSpec, on size: ProSize) -> ProSlide {
        var s = slide(look, on: size), l = s.elements
        for i in l.indices where isOpen(l[i]) { link(&l[i], to: t) }
        s.elements = l
        return s
    }
    /// The look with some digits to see while it is edited.
    static func shown(_ s: ProSlide, _ digits: String) -> ProSlide {
        var s = s, l = s.elements
        for i in l.indices where isOpen(l[i]) { PropArt.setText(&l[i], digits) }
        s.elements = l
        return s
    }
    /// After the slide editor: something must still show the time.
    static func repaired(_ s: ProSlide) -> ProSlide {
        var s = s, l = s.elements
        if l.contains(where: isOpen) { return s }
        if let i = l.firstIndex(where: isTimer) ?? l.firstIndex(where: { $0.rtf != nil }) { link(&l[i], to: nil) } else { l += standard(on: s.size).elements }
        s.elements = l
        return s
    }
}
