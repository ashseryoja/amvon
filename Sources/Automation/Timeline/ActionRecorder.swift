import Foundation
import Combine
import Core
import ProFormat

/// Finds what the user did among everything that ran. One click on a slide also starts its media and macros; only the slide should be recorded.
@MainActor final class ActionRecorder {
    enum Event: Equatable { case ran(Command), shown(document: URL, cue: ProCue, position: Int?) }
    struct Action: Equatable { var command: Command; var position: Int? = nil }

    /// While true, events are not the user's: a timeline or a schedule is running its own commands.
    var isMuted = false
    var recorded: (Action) -> Void = { _ in }
    private var events: [Event] = [], bag: Set<AnyCancellable> = []
    private let context: AppContext

    init(_ c: AppContext) {
        context = c
        c.commands.performed.sink { [weak self] in self?.add(.ran($0)) }.store(in: &bag)
        c.didShow.sink { [weak self] d, cue in self?.add(.shown(document: d.url, cue: cue, position: [c.live.slide, c.live.announcement].compactMap { $0 }.first { $0.document == d.url && $0.cueID == cue.id }?.index)) }.store(in: &bag)
    }
    private func add(_ e: Event) {
        guard !isMuted else { return }
        // Everything one action causes happens before the main queue gets to the next block.
        if events.isEmpty { DispatchQueue.main.async { MainActor.assumeIsolated { [weak self] in self?.flush() } } }
        events.append(e)
    }
    func flush() {
        let all = events; events = []
        let ws = context.workspace
        for a in Self.actions(all, macro: { id, name in (ws.macros.items.first { $0.id.caseInsensitiveCompare(id) == .orderedSame } ?? ws.macros.items.first { $0.name == name })?.commands ?? [] }, own: { cue in cue.actions.filter(\.isEnabled).flatMap { $0.commands(in: self.context) } }) { recorded(a) }
    }
    /// The same command, even when it was put together twice: media get a new identifier each time a slide is read.
    private static func same(_ a: Command, _ b: Command) -> Bool {
        switch (a, b) {
        case (.media(let x), .media(let y)), (.audio(let x), .audio(let y)): x.path == y.path
        case (.macro(let x, let n), .macro(let y, let m)): x.caseInsensitiveCompare(y) == .orderedSame || (!n.isEmpty && n == m)
        default: a == b
        }
    }

    /// `macro` gives the commands of a macro, `own` those a slide runs by itself.
    static func actions(_ e: [Event], macro: (String, String) -> [Command], own: (ProCue) -> [Command]) -> [Action] {
        /// Index after the commands a slide ran by itself, if they lead straight to `shown`.
        func afterSlide(_ i: Int) -> Int? {
            for j in i..<e.count {
                guard case .shown(_, let cue, _) = e[j] else { continue }
                // The order in which a slide runs its own actions is not this module's business, so each is ticked off once.
                var k = i, left = own(cue)
                while k < j, case .ran(let c) = e[k], let n = left.firstIndex(where: { same($0, c) }) { left.remove(at: n); k = after(k) }
                return k == j ? j + 1 : nil
            }
            return nil
        }
        /// Index after a command and everything it caused.
        func after(_ i: Int) -> Int {
            guard i < e.count, case .ran(let c) = e[i] else { return i + 1 }
            switch c {
            case .macro(let id, let name):
                var k = i + 1
                for child in macro(id, name) { if k < e.count, case .ran(let c) = e[k], same(c, child) { k = after(k) } }
                return k
            case .slide, .nextSlide, .previousSlide: return afterSlide(i + 1) ?? i + 1
            default: return i + 1
            }
        }
        var out: [Action] = [], i = 0
        func slide(_ j: Int) -> Action? { if case .shown(let u, let cue, let p) = e[j] { return Action(command: .slide(presentation: u.path, cue: cue.id), position: p) }; return nil }
        while i < e.count {
            if let j = afterSlide(i) { if let a = slide(j - 1) { out.append(a) }; i = j; continue }
            guard case .ran(let c) = e[i] else { i += 1; continue }
            let j = after(i)
            switch c {
            case .slide, .nextSlide, .previousSlide: if j > i + 1, let a = slide(j - 1) { out.append(a) } // the slide itself, so the cue means the same later
            default: out.append(Action(command: c))
            }
            i = j
        }
        return out
    }
}
