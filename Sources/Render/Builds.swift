import Foundation
import Core
import ProFormat

/// When the objects of a slide appear and disappear. Step 0 runs by itself; each later step waits for one click.
public struct BuildSchedule: Equatable, Sendable {
    public struct Event: Equatable, Sendable { public var element: String; public var isIn: Bool; public var step: Int; public var begin: Double; public var transition: Core.Transition }
    public private(set) var events: [Event] = []
    /// Clicks needed before the slide is complete.
    public private(set) var clicks = 0

    public init(_ slide: ProSlide) {
        struct Build { var id: String, element: String, isIn: Bool, start: ProBuild.Start, delay: Double, transition: Core.Transition }
        var builds: [Build] = []
        for (field, isIn) in [(2, true), (3, false)] {
            for e in slide.elements where e.raw.message(field)?.fields.isEmpty == false {
                guard let b = isIn ? e.buildIn : e.buildOut else { continue }
                builds.append(Build(id: b.id, element: e.id, isIn: isIn, start: b.start, delay: max(0, b.delay), transition: e.raw.at(field, 5).flatMap(Core.Transition.stored) ?? Core.Transition(.cut, duration: 0)))
            }
        }
        guard !builds.isEmpty else { return }
        // The stored order names builds; some files name elements. Builds missing from it follow at the end.
        var ordered: [Build] = []
        for id in slide.buildOrder.map({ $0.uppercased() }) {
            for b in builds where b.id.uppercased() == id || b.element.uppercased() == id { ordered.append(b) }
            builds.removeAll { $0.id.uppercased() == id || $0.element.uppercased() == id }
        }
        var step = 0, begin = 0.0, end = 0.0
        for b in ordered + builds {
            var at = step
            switch b.start {
            case .onClick: step += 1; at = step; begin = b.delay
            case .withPrevious: begin += b.delay
            case .afterPrevious: begin = end + b.delay
            case .withSlide: events.append(Event(element: b.element, isIn: b.isIn, step: 0, begin: b.delay, transition: b.transition)); if step == 0 { begin = b.delay; end = b.delay + b.transition.length }; continue
            }
            end = begin + b.transition.length
            events.append(Event(element: b.element, isIn: b.isIn, step: at, begin: begin, transition: b.transition))
        }
        clicks = step
    }
    public func has(_ element: String) -> Bool { events.contains { $0.element == element } }
    /// Whether an element is on screen once every step up to and including `step` has finished; -1 is the moment before anything ran.
    public func isShown(_ element: String, after step: Int) -> Bool {
        let own = events.filter { $0.element == element }
        guard let first = own.first else { return true }
        let done = own.filter { $0.step <= step }.max { ($0.step, $0.begin) < ($1.step, $1.begin) }
        return done?.isIn ?? !first.isIn
    }
}

extension Core.Transition {
    var length: Double { kind == .cut ? 0 : max(0, duration) }
    var isInstant: Bool { length <= 0 }

    /// The slide's own transition, or nil to use the global one. A record whose effect is switched off does not count,
    /// except a cut: that one is always stored as switched off.
    static func own(_ slide: ProSlide) -> Core.Transition? { slide.raw.message(5).flatMap(stored) }
    static func stored(_ record: WireMessage) -> Core.Transition? {
        guard let effect = record.message(3) else { return nil }
        let t = Core.Transition(raw: record)
        return t.kind == .cut || effect.bool(2) ? Core.Transition(t.kind, duration: min(max(t.duration, 0), 60)) : nil
    }
}

@MainActor public enum Builds {
    /// Runs the next on-click build of the slide on air. False when it has none left, and the next slide is due.
    public static func advance(_ live: LiveState) -> Bool {
        guard let s = live.slide, s.buildStep < BuildSchedule(s.slide).clicks else { return false }
        live.slide?.buildStep += 1
        return true
    }
    /// The same for the slide of the announcements.
    public static func advanceAnnouncement(_ live: LiveState) -> Bool {
        guard let s = live.announcement, s.buildStep < BuildSchedule(s.slide).clicks else { return false }
        live.announcement?.buildStep += 1
        return true
    }
}
