import Combine
import Core
import Foundation
import ProFormat

/// Moves on by itself after the time a slide asks for. The main slide and announcements run independently.
@MainActor final class AutoAdvance: ObservableObject {
    struct Run: Equatable { var stamp: UUID; var due: Date; var seconds: Double; var target: ProAdvance.Target }
    private let context: AppContext
    @Published private(set) var slide: Run?
    @Published private(set) var announcement: Run?
    /// Stops the clock; switching back on starts the current slide's time again.
    @Published var isPaused = false { didSet { guard isPaused != oldValue else { return }; if isPaused { cancel(false); cancel(true) } else { start(context.live.slide, false); start(context.live.announcement, true) } } }
    private var timers: [Bool: Timer] = [:]
    private var bag: Set<AnyCancellable> = []

    init(_ c: AppContext) {
        context = c
        // A slide that is only redrawn after an edit keeps its cue and place, and so its time.
        func key(_ s: LiveSlide?) -> [String]? { s.map { [$0.document?.path ?? "", $0.cueID] } }
        c.didShow.sink { [weak self] _, _ in
            guard let self else { return }
            let l = self.context.live
            if let s = l.slide, s.stamp != self.seen[false] { self.start(s, false) }
            if let a = l.announcement, a.stamp != self.seen[true] { self.start(a, true) }
        }.store(in: &bag)
        c.live.$slide.map { $0 == nil }.removeDuplicates().sink { [weak self] empty in if empty { self?.cancel(false) } }.store(in: &bag)
        c.live.$announcement.map { $0 == nil }.removeDuplicates().sink { [weak self] empty in if empty { self?.cancel(true) } }.store(in: &bag)
    }
    private var seen: [Bool: UUID] = [:]
    private func cancel(_ side: Bool) { timers[side]?.invalidate(); timers[side] = nil; if side { if announcement != nil { announcement = nil } } else if slide != nil { slide = nil } }
    private func start(_ s: LiveSlide?, _ side: Bool) {
        cancel(side)
        guard let s else { return }
        seen[side] = s.stamp
        guard !isPaused, let url = s.document, let a = context.documents.opened(url)?.content.cue(s.cueID)?.advance else { return }
        let wait = max(a.seconds, 0.1), run = Run(stamp: s.stamp, due: Date().addingTimeInterval(wait), seconds: wait, target: a.target)
        if side { announcement = run } else { slide = run }
        let t = Timer(timeInterval: wait, repeats: false) { [weak self] _ in MainActor.assumeIsolated { self?.fire(side) } }
        t.tolerance = 0.01
        RunLoop.main.add(t, forMode: .common) // also while a menu is open or a window is dragged
        timers[side] = t
    }
    func fire(_ side: Bool) {
        guard let run = side ? announcement : slide, let s = side ? context.live.announcement : context.live.slide, let url = s.document, let d = context.documents.opened(url) else { cancel(side); return }
        cancel(side)
        let seq = d.sequence(), first = seq.firstIndex { $0.cue.isEnabled }
        if run.target == .first { if let i = first { context.commands.show(cue: seq[i].cue.id, in: d, position: i, asAnnouncement: side) }; return }
        if !side { context.commands.run(.nextSlide); return }
        if let i = seq.indices.dropFirst(s.index + 1).first(where: { seq[$0].cue.isEnabled }) { context.commands.show(cue: seq[i].cue.id, in: d, position: i, asAnnouncement: true) }
    }
}
