import Core
import Foundation
import ProFormat
import Render

/// Live sources a text can be linked to: exactly those `LiveValues` can fill in.
enum LinkKind: String, CaseIterable, Identifiable {
    case slideText, nextText, notes, nextNotes, element, timer, clock, videoCountdown, audioCountdown, timecode, group, label, slideCount, slidesLeft, slideTotal, presentation, credits, recording
    var id: String { rawValue }
    var title: String {
        switch self {
        case .slideText: "Current slide text"; case .nextText: "Next slide text"; case .notes: "Current slide notes"; case .nextNotes: "Next slide notes"; case .element: "Another object"
        case .timer: "Timer"; case .clock: "Clock"; case .videoCountdown: "Video countdown"; case .audioCountdown: "Audio countdown"; case .timecode: "Timecode"
        case .group: "Group name"; case .label: "Slide label"; case .slideCount: "Slide number"; case .slidesLeft: "Slides left"; case .slideTotal: "Number of slides"; case .presentation: "Presentation name"; case .credits: "Song credits"; case .recording: "Recording status"
        }
    }
    /// Words shown on the canvas and in the file until the real value arrives.
    var sample: String {
        switch self {
        case .timer, .videoCountdown, .audioCountdown: "0:00"; case .clock: "12:00"; case .timecode: "00:00:00:00"; case .slideCount, .slidesLeft, .slideTotal: "1"; default: title
        }
    }
    static let menu: [(String, [LinkKind])] = [("Slide", [.slideText, .nextText, .notes, .nextNotes, .element, .group, .label, .slideCount, .slidesLeft, .slideTotal]), ("Time", [.timer, .clock, .videoCountdown, .audioCountdown, .timecode]), ("Other", [.presentation, .credits, .recording])]

    init?(_ e: ProElement) { guard e.raw.has(6), let l = e.textLink else { return nil }; self.init(l) }
    /// Nil for sources this app keeps but cannot fill in.
    init?(_ link: WireMessage) {
        guard let n = link.fields.first?.number else { return nil }
        let m = link.message(n)
        switch n {
        case 2: self = .element
        case 3: self = .timer
        case 4: self = .clock
        case 10: switch (m?.int(1) ?? 0, m?.int(2) ?? 0) { case (0, 0): self = .slideText; case (_, 0): self = .nextText; case (0, 1): self = .notes; case (_, 1): self = .nextNotes; default: return nil }
        case 12: self = .videoCountdown
        case 23: self = .audioCountdown
        case 33: self = .timecode
        case 15 where m?.int(1) ?? 0 == 0: self = .group
        case 25 where m?.int(1) ?? 0 == 0: self = .label
        case 22: self = [0: .slideCount, 1: .slidesLeft, 2: .slideTotal][m?.int(1) ?? 0] ?? .slideCount
        case 24: self = .presentation
        case 14: self = .credits
        case 20: self = .recording
        default: return nil
        }
    }
    func link(target: ProReference? = nil) -> WireMessage {
        var l = WireMessage(), m = WireMessage()
        func ref(_ r: ProReference) { m.edit([1]) { $0.set(1, string: r.id) }; m.set(2, string: r.name) }
        switch self {
        case .element: if let target { ref(target) }; l.set(2, message: m)
        // Without a time format ProPresenter shows nothing. This is its own usual one, 05:00, and hours once there are any.
        case .timer: if let target { ref(target) }; m.edit([3]) { $0.set(1, int: 3); $0.set(2, int: 2); $0.set(3, int: 2) }; m.set(4, string: "${timer}"); l.set(3, message: m)
        case .clock: m.edit([5]) { $0.set(3, int: 1) }; l.set(4, message: m)
        case .slideText: l.set(10, message: m)
        case .nextText: m.set(1, int: 1); l.set(10, message: m)
        case .notes: m.set(2, int: 1); l.set(10, message: m)
        case .nextNotes: m.set(1, int: 1); m.set(2, int: 1); l.set(10, message: m)
        case .videoCountdown: l.set(12, message: m)
        case .audioCountdown: l.set(23, message: m)
        case .timecode: l.set(33, message: m)
        case .group: l.set(15, message: m)
        case .label: l.set(25, message: m)
        case .slideCount: l.set(22, message: m)
        case .slidesLeft: m.set(1, int: 1); l.set(22, message: m)
        case .slideTotal: m.set(1, int: 2); l.set(22, message: m)
        case .presentation: l.set(24, message: m)
        case .credits: l.set(14, message: m)
        case .recording: l.set(20, message: m)
        }
        return l
    }
}
