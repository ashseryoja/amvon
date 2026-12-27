import AppKit
import Core
import ProFormat

/// Values that change while on air, read from LiveState.
@MainActor public struct LiveValues {
    let context: AppContext
    public init(_ c: AppContext) { context = c }

    // MARK: Linked text
    public func text(_ e: ProElement) -> NSAttributedString? { text(e, in: nil) }
    /// Text for an element that shows something live, in the element's own style. Nil keeps the stored text.
    func text(_ e: ProElement, in slide: ProSlide?) -> NSAttributedString? {
        guard let link = Self.links(e).first(where: { $0.fields.first?.number != 9 }) else { return nil }
        let value: String?
        if let m = link.message(2) { value = slide.flatMap { other(m.message(1)?.string(1) ?? "", m.string(2) ?? "", in: $0) }.map(RichText.plain) } else { value = string(link) }
        guard let value else { return nil }
        // ProPresenter stores no words for a live text, only how they would look.
        var a = RichText.baseAttributes(e)
        if let m = link.message(3), let id = timer(m), let c = timerColor(id, m) { a[.foregroundColor] = c.ns }
        return NSAttributedString(string: value, attributes: a)
    }
    static func links(_ e: ProElement) -> [WireMessage] { e.raw.has(6) ? e.raw.messages(6) : [] }
    /// Another element of the same slide, by identifier first and then by name.
    private func other(_ id: String, _ name: String, in slide: ProSlide) -> ProElement? {
        let all = slide.elements
        return all.first { !id.isEmpty && $0.id.caseInsensitiveCompare(id) == .orderedSame } ?? all.first { !name.isEmpty && $0.name.caseInsensitiveCompare(name) == .orderedSame }
    }
    private func timer(_ m: WireMessage) -> UUID? { timer(m.message(1)?.string(1) ?? "", m.string(2) ?? "") }
    private func timer(_ id: String, _ name: String) -> UUID? {
        let all = context.workspace.timers.items
        return (all.first { $0.id.uuidString.caseInsensitiveCompare(id) == .orderedSame } ?? all.first { !name.isEmpty && $0.name == name })?.id
    }
    public func string(_ link: WireMessage) -> String? {
        let live = context.live
        guard let f = link.fields.first else { return nil }
        let m = link.message(f.number)
        switch f.number {
        case 3:
            // A song from another computer may name a timer nobody has here: its stored text stays.
            guard let m, let id = timer(m) else { return nil }
            return Self.fill(m.string(4), live.timerSeconds[id].flatMap { s in m.message(3).flatMap { Self.time(s, format: $0) } } ?? live.timerText[id] ?? "")
        case 4: return Self.clockText(Date(), format: m?.message(5))
        case 10:
            let s = m?.int(1) == 1 ? live.slide?.next : live.slide?.slide
            switch m?.int(2) ?? 0 {
            case 1: return RichText.parse(s?.notesRTF).string
            case 2:
                let name = m?.string(4) ?? ""
                return s?.elements.first { $0.name.caseInsensitiveCompare(name) == .orderedSame }.map(RichText.plain) ?? ""
            default: return Self.words(s)
            }
        case 11: return "" // the stage message of ProPresenter, which has no counterpart
        case 12: return live.videoRemaining.map { Self.remaining($0, m) } ?? ""
        case 23: return live.audioRemaining.map { Self.remaining($0, m) } ?? ""
        case 14: return credits()
        case 15: return m?.int(1) == 1 || m?.int(1) == 2 ? nil : live.slide?.groupName ?? ""
        case 17: return RichText.parse(live.slide?.slide.notesRTF).string
        case 20: return m?.has(2) == true ? nil : Self.recording(live.isRecording)
        case 22:
            guard let s = live.slide else { return "" }
            return switch m?.int(1) ?? 0 { case 1: "\(s.total - s.index - 1)"; case 2: "\(s.total)"; default: "\(s.index + 1)" }
        case 24: return (m?.int(1) == 1 ? live.announcement : live.slide)?.document?.deletingPathExtension().lastPathComponent ?? ""
        case 25: return m?.int(1) == 1 ? nil : cue()?.label?.text ?? ""
        case 33: return live.timecode
        default: return nil
        }
    }
    /// The words of a slide in reading order. Boxes are stored back to front, which says nothing about their place.
    static func words(_ s: ProSlide?) -> String {
        guard let s else { return "" }
        let boxes = s.elements.filter { !$0.isHidden && $0.rtf != nil }.map { (at: $0.frame, text: RichText.plain($0).trimmingCharacters(in: .whitespacesAndNewlines)) }.filter { !$0.text.isEmpty }
        return boxes.enumerated().sorted { ($0.element.at.y, $0.element.at.x, Double($0.offset)) < ($1.element.at.y, $1.element.at.x, Double($1.offset)) }.map(\.element.text).joined(separator: "\n")
    }
    /// A text with a time format of its own brings its colours too; the others follow the look of timers.
    private func timerColor(_ id: UUID, _ link: WireMessage) -> ProColor? {
        guard link.has(3) else { return context.live.timerColor[id] }
        guard let now = context.live.timerSeconds[id] else { return nil }
        func at(_ m: WireMessage) -> Double { m.double(1) ?? 0 }
        // A countdown reaches its colours from above, a timer that counts up from below.
        let countsUp = if case .elapsed? = context.workspace.timers.items.first(where: { $0.id == id })?.kind { true } else { false }
        let reached = link.messages(5).filter { countsUp ? now >= at($0) : now <= at($0) }.sorted { at($0) < at($1) }
        return (countsUp ? reached.last : reached.first)?.message(2).map(ProColor.init(raw:))
    }
    /// A time as `.pro` files describe it: hours, minutes, seconds and parts of a second, each left out, short (5), long (05), or gone while it is zero.
    static func time(_ value: Double, format f: WireMessage) -> String? {
        let tenths = Int((abs(value) * 10).rounded()), whole = tenths / 10
        let style = (1...4).map { f.int($0) ?? 0 }, hasHours = style[0] != 0, hasMinutes = style[1] != 0
        // What is not shown is counted in the next smaller part, so nothing disappears.
        let hours = hasHours ? whole / 3600 : 0, minutes = hasMinutes ? (whole - hours * 3600) / 60 : 0, seconds = whole - hours * 3600 - minutes * 60
        var parts: [String] = []
        for (v, s) in zip([hours, minutes, seconds], style) where s != 0 {
            if s >= 3, v == 0, parts.isEmpty { continue }
            parts.append((s == 2 || s == 4 || !parts.isEmpty) && v < 10 ? "0\(v)" : "\(v)")
        }
        if parts.isEmpty { guard style.contains(where: { $0 != 0 }) else { return nil }; parts = ["0"] }
        let fraction = style[3] != 0 && !(f.bool(7) && whole >= 60) ? ".\(tenths % 10)" : ""
        return (value < 0 && tenths > 0 ? "-" : "") + parts.joined(separator: ":") + fraction
    }
    /// Words around a time, such as "Starts in ${timer}". Without a place for the time only the time is shown.
    static func fill(_ words: String?, _ time: String) -> String {
        guard !time.isEmpty, let words, words.contains("${") else { return time }
        return words.replacingOccurrences(of: "\\$\\{[^}]*\\}", with: NSRegularExpression.escapedTemplate(for: time), options: .regularExpression)
    }
    /// What is left of a video or a sound, in the format the text asks for.
    private static func remaining(_ s: Double, _ m: WireMessage?) -> String {
        let f = m?.message(1), whole = (f?.int(4) ?? 0) == 0 ? s.rounded(.up) : s
        return fill(m?.string(2), f.flatMap { time(whole, format: $0) } ?? duration(s))
    }
    /// The slide with the time of its timers written in, for pictures of it. ProPresenter leaves such texts empty.
    public func withTimers(_ s: ProSlide) -> ProSlide {
        guard s.elements.contains(where: { $0.linkedTimer != nil }) else { return s }
        var out = s
        for (i, e) in s.elements.enumerated() where e.linkedTimer != nil {
            guard var t = text(e, in: s) else { continue }
            if t.length == 0 { t = NSAttributedString(string: Self.fill(e.textLink?.message(3)?.string(4), "0:00"), attributes: RichText.baseAttributes(e)) }
            out.elements[i].rtf = RichText.encode(t)
        }
        return out
    }
    /// Whether some text on this slide shows parts of a second of a timer.
    public static func showsTenths(_ s: ProSlide) -> Bool { s.elements.contains { e in links(e).contains { ($0.message(3)?.message(3)?.int(4) ?? 0) != 0 } } }
    static func recording(_ on: Bool) -> String { on ? "Recording" : "Not recording" }
    private func document() -> ProPresentation? { context.live.slide?.document.flatMap { try? context.documents.document($0).content } }
    private func cue() -> ProCue? { context.live.slide.flatMap { s in document()?.cue(s.cueID) } }
    /// Song credits as stored in the presentation: title, author, publisher and number.
    private func credits() -> String {
        guard let c = document()?.raw.message(14) else { return "" }
        let year = c.int(5).map { "© \($0)" }, number = c.int(6).flatMap { $0 > 0 ? "CCLI \($0)" : nil }
        return [c.string(3), c.string(1), [year, c.string(4)].compactMap { $0 }.joined(separator: " "), number].compactMap { $0 }.filter { !$0.isEmpty }.joined(separator: "\n")
    }

    // MARK: Conditions
    public func isVisible(_ e: ProElement) -> Bool { isVisible(e, in: nil) }
    /// Hidden objects stay hidden; others follow their conditions, if they have any.
    func isVisible(_ e: ProElement, in slide: ProSlide?) -> Bool {
        guard !e.isHidden else { return false }
        guard e.raw.has(6), let v = e.visibility else { return true }
        let results = v.conditions.compactMap { holds($0, in: slide) }
        guard !results.isEmpty else { return true }
        return switch v.mode { case .all: !results.contains(false); case .any: results.contains(true); case .none: !results.contains(true) }
    }
    /// Nil for a condition this app cannot judge, which then does not count.
    private func holds(_ c: ProVisibility.Condition, in slide: ProSlide?) -> Bool? {
        let live = context.live
        func playing(_ p: ProVisibility.Playing, _ remaining: Double?, _ layer: OutputLayer, _ item: MediaItem?) -> Bool {
            let runs = context.playback?.playback(layer)?.isPlaying ?? ((remaining ?? 0) > 0)
            return switch p { case .hasTimeLeft: (remaining ?? 0) > 0; case .hasEnded: item != nil && (remaining ?? 0) <= 0; case .isRunning: runs; case .isStopped: !runs; case .isLooping: item?.playback == .loop; case .isNotLooping: item?.playback != .loop }
        }
        switch c {
        case .element(let id, let name, let hasText):
            guard let slide, let o = other(id, name, in: slide) else { return nil }
            return hasText != (text(o, in: slide)?.string ?? RichText.plain(o)).trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
        case .timer(let id, let name, let p):
            guard let timer = timer(id, name) else { return nil }
            let t = live.timerText[timer] ?? "", left = Self.isPositive(t)
            return switch p { case .hasTimeLeft: left; case .hasEnded: !t.isEmpty && !left; case .isRunning: TimerActivity.shared.isRunning(timer, live); case .isStopped: !TimerActivity.shared.isRunning(timer, live); case .isLooping, .isNotLooping: nil }
        case .video(let p): return playing(p, live.videoRemaining, .media, live.media?.item)
        case .audio(let p): return playing(p, live.audioRemaining, .audio, live.audio?.item)
        case .recording(let on): return live.isRecording == on
        case .videoInput(let i, let on):
            let inputs = context.workspace.media.items.flatMap(\.items).filter { $0.kind == .input }
            return (live.videoInput.map { id in inputs.firstIndex { $0.id == id } == i } ?? false) == on
        case .other: return nil
        }
    }
    /// Whether a timer text such as "4:05" still has time on it; "0:00" and "-0:03" do not.
    static func isPositive(_ s: String) -> Bool { !s.hasPrefix("-") && !s.hasPrefix("−") && !s.hasPrefix("+") && s.contains { $0.isNumber && $0 != "0" } }

    /// Everything a part shows right now, ready to be drawn elsewhere.
    func content(of part: SlidePlan.Part, in slide: ProSlide) -> LiveContent {
        guard part.element != nil, let e = part.elements.first, e.raw.has(6) else { return LiveContent() }
        var c = LiveContent(text: e.rtf == nil ? nil : text(e, in: slide), isVisible: isVisible(e, in: slide))
        for link in Self.links(e) {
            guard let f = link.fields.first else { continue }
            let m = link.message(f.number)
            switch f.number {
            case 13: c.slide = m?.int(1) == 1 ? context.live.slide?.next : context.live.slide?.slide
            case 16: if (m?.int(1) ?? 0) == 0 { c.fill = groupColor() }
            case 21: c.fill = context.live.isRecording ? ProColor(0.9, 0.2, 0.2) : ProColor(0.35, 0.35, 0.35)
            case 26: if (m?.int(1) ?? 0) == 0 { c.fill = cue()?.label?.color }
            default: break
            }
        }
        return c
    }
    private func groupColor() -> ProColor? {
        guard let name = context.live.slide?.groupName else { return nil }
        return document()?.groups.first { $0.name == name }?.color ?? context.workspace.groupColors.items.first { $0.name == name }?.color
    }
    /// Changes whenever the slide has to be drawn again.
    public func signature(_ s: ProSlide) -> [String] { s.elements.compactMap { e in e.raw.has(6) ? (isVisible(e, in: s) ? text(e, in: s)?.string : "\u{0}") : nil } }

    // MARK: Words for times
    static let clock: DateFormatter = { let f = DateFormatter(); f.timeStyle = .short; return f }()
    private static var clocks: [String: DateFormatter] = [:]
    /// Follows the clock format of the element: date and time styles, and 24 hours if asked for.
    static func clockText(_ d: Date, format: WireMessage?) -> String {
        guard let format, !format.fields.isEmpty else { return clock.string(from: d) }
        func style(_ n: Int?) -> DateFormatter.Style { DateFormatter.Style(rawValue: UInt(min(max(n ?? 0, 0), 4))) ?? .none }
        let day = style(format.int(2)), time = style(format.int(3)), full = format.bool(4), key = "\(day.rawValue)-\(time.rawValue)-\(full)"
        if clocks[key] == nil {
            let f = DateFormatter(); f.dateStyle = day; f.timeStyle = day == .none && time == .none ? .short : time
            if full, let p = f.dateFormat { f.dateFormat = p.replacingOccurrences(of: "h", with: "H").replacingOccurrences(of: "\\s*a", with: "", options: .regularExpression) }
            clocks[key] = f
        }
        return clocks[key]!.string(from: d)
    }
    public static func duration(_ s: Double) -> String {
        let t = Int(abs(s).rounded(.up)), sign = s < 0 ? "-" : ""
        return t >= 3600 ? String(format: "%@%d:%02d:%02d", sign, t / 3600, t / 60 % 60, t % 60) : String(format: "%@%d:%02d", sign, t / 60, t % 60)
    }
}

/// Timers publish only their text, so a timer counts as running while that text keeps changing.
@MainActor final class TimerActivity {
    static let shared = TimerActivity()
    private var seen: [UUID: (text: String, changed: Date)] = [:]
    func isRunning(_ id: UUID, _ live: LiveState, now: Date = Date()) -> Bool {
        let text = live.timerText[id] ?? ""
        guard let last = seen[id] else { seen[id] = (text, .distantPast); return false }
        if last.text != text { seen[id] = (text, now); return !text.isEmpty }
        return now.timeIntervalSince(last.changed) < 1.6
    }
}
