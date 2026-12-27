import Foundation
import Core

/// Message text with `{tokens}`. Timers are stored by identifier and shown by name.
enum Template {
    enum Part: Equatable { case text(String), field(String), timer(UUID), clock, clockSeconds, date }
    static let clockSecondsKey = "clock:seconds", dateKey = "clock:date"
    private static let pattern = try! NSRegularExpression(pattern: "\\{([^{}\\n]+)\\}")

    static func parts(_ s: String) -> [Part] {
        let ns = s as NSString
        var out: [Part] = [], at = 0
        for m in pattern.matches(in: s, range: NSRange(location: 0, length: ns.length)) {
            if m.range.location > at { out.append(.text(ns.substring(with: NSRange(location: at, length: m.range.location - at)))) }
            out.append(part(ns.substring(with: m.range(at: 1)))); at = NSMaxRange(m.range)
        }
        if at < ns.length { out.append(.text(ns.substring(from: at))) }
        return out
    }
    private static func part(_ key: String) -> Part {
        switch key {
        case "clock": return .clock
        case clockSecondsKey: return .clockSeconds
        case dateKey: return .date
        default:
            if key.hasPrefix("timer:"), let id = UUID(uuidString: String(key.dropFirst(6))) { return .timer(id) }
            return .field(key)
        }
    }
    static func key(_ p: Part) -> String {
        switch p { case .text(let s): s; case .field(let s): "{\(s)}"; case .timer(let id): "{timer:\(id.uuidString)}"; case .clock: "{clock}"; case .clockSeconds: "{\(clockSecondsKey)}"; case .date: "{\(dateKey)}" }
    }
    /// Names of the texts to fill in, each once, in order.
    static func fields(_ s: String) -> [String] {
        var seen: Set<String> = []
        return parts(s).compactMap { if case .field(let f) = $0, seen.insert(f).inserted { f } else { nil } }
    }
    static func timers(_ s: String) -> [UUID] {
        var seen: Set<UUID> = []
        return parts(s).compactMap { if case .timer(let id) = $0, seen.insert(id).inserted { id } else { nil } }
    }

    // MARK: Editing form
    /// Timers with equal names get a number, so each name means one timer.
    static func names(_ timers: [TimerSpec]) -> [(name: String, id: UUID)] {
        var used: Set<String> = []
        return timers.map { t in
            let base = t.name.replacingOccurrences(of: "[{}\\n]", with: "", options: .regularExpression).trimmingCharacters(in: .whitespaces)
            var name = base.isEmpty ? "Timer" : base, n = 2
            while !used.insert(name.lowercased()).inserted { name = "\(base.isEmpty ? "Timer" : base) \(n)"; n += 1 }
            return (name, t.id)
        }
    }
    static func shown(_ s: String, _ timers: [TimerSpec]) -> String {
        let names = names(timers)
        return parts(s).map { p in
            switch p {
            case .timer(let id): "{timer: \(names.first { $0.id == id }?.name ?? "deleted")}"
            case .clockSeconds: "{clock with seconds}"
            case .date: "{date}"
            default: key(p)
            }
        }.joined()
    }
    static func stored(_ s: String, _ timers: [TimerSpec]) -> String {
        let names = names(timers)
        return parts(s).map { p in
            guard case .field(let f) = p else { return key(p) }
            switch f.trimmingCharacters(in: .whitespaces).lowercased() {
            case "clock": return key(.clock)
            case "clock with seconds": return key(.clockSeconds)
            case "date": return key(.date)
            case let l where l.hasPrefix("timer:"):
                let name = l.dropFirst(6).trimmingCharacters(in: .whitespaces)
                return names.first { $0.name.lowercased() == name }.map { key(.timer($0.id)) } ?? key(p)
            default: return key(p)
            }
        }.joined()
    }
    /// One line for lists: what the message says with these values.
    @MainActor static func preview(_ s: String, values: [String: String], timerText: [UUID: String], now: Date) -> String {
        parts(s).map { p in
            switch p {
            case .text(let t): t
            case .field(let f): values[f].flatMap { $0.isEmpty ? nil : $0 } ?? "‹\(f)›"
            case .timer(let id): timerText[id].flatMap { $0.isEmpty ? nil : $0 } ?? "–:––"
            case .clock: clock.string(from: now); case .clockSeconds: seconds.string(from: now); case .date: date.string(from: now)
            }
        }.joined().replacingOccurrences(of: "\n", with: " ")
    }
    static let clock: DateFormatter = { let f = DateFormatter(); f.timeStyle = .short; return f }()
    static let seconds: DateFormatter = { let f = DateFormatter(); f.timeStyle = .medium; return f }()
    static let date: DateFormatter = { let f = DateFormatter(); f.dateStyle = .long; return f }()
}
