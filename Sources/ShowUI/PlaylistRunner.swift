import AppKit
import Combine
import Core
import ProFormat
import Render

/// Goes through a playlist: which entry is open, which one was shown last, and what comes after it.
/// It does not know how a presentation is opened: whoever owns the runner does that and answers with the document.
@MainActor final class PlaylistRunner: ObservableObject {
    struct Place: Equatable { var playlist: UUID, item: UUID }
    typealias Opener = (_ url: URL, _ place: Place, _ arrangement: String?) -> PresentationDocument?

    /// The entry the open presentation came from.
    @Published private(set) var open: Place?
    /// The entry that was shown last; the playlist goes on from here.
    @Published private(set) var shown: Place?
    /// The same for the announcements, which run beside the main slides.
    @Published private(set) var announced: Place?
    /// A clip or a picture of the playlist took the place of the slides.
    @Published private(set) var isBetweenPresentations = false

    private let context: AppContext, continues: () -> Bool, opener: Opener
    private var bag: Set<AnyCancellable> = []

    init(_ c: AppContext, continues: @escaping () -> Bool, opener: @escaping Opener) {
        context = c; self.continues = continues; self.opener = opener
        c.reachedEnd.sink { [weak self] d in if let self, self.continues() { self.go(d, from: self.shown) } }.store(in: &bag)
        c.commands.register { [weak self] c in
            guard let self else { return false }
            let d: Int; switch c { case .nextSlide: d = 1; case .previousSlide: d = -1; default: return false }
            if let a = self.detoured { return self.step(announcement: a, d) }
            return self.isBetweenPresentations && self.go(d, from: self.shown)
        }
    }

    // MARK: What happened
    /// A presentation was opened, from an entry or by itself.
    func opened(at place: Place?) { isBetweenPresentations = false; open = place }
    /// A slide of the open presentation was shown, on the main layer or among the announcements.
    func noteShown(announced on: Bool) { if on { announced = open } else { isBetweenPresentations = false; shown = open; detour = nil } }

    // MARK: Going on
    /// Plays the picture, video or sound of an entry.
    func play(_ item: PlaylistItem, at place: Place) {
        guard case .media = item.content, let url = context.locate(item), var m = MediaItem(file: url) else { NSSound.beep(); return }
        shown = place; isBetweenPresentations = true; detour = nil
        if m.kind == .audio { context.commands.run(.audio(m)); return }
        // A clip from the plan is meant to be seen, so the words leave the screen; and it plays once.
        m.isForeground = true; m.playback = .stop
        context.commands.run(.clear(.slide)); context.commands.run(.media(m))
    }
    /// Set while the playlist has gone on from the main slides into an announcement. “Next” then goes through that first, although the main slides are still there below it.
    private var detour: (announcement: URL, over: UUID?)?
    private var detoured: PresentationDocument? {
        guard let t = detour, let a = context.live.announcement?.document, a == t.announcement, context.live.slide?.stamp == t.over else { return nil }
        return context.documents.opened(a)
    }
    /// One slide on or back within an announcement. After its last one the playlist goes on, and the announcement makes room for what follows.
    @discardableResult func step(announcement doc: PresentationDocument, _ d: Int) -> Bool {
        if d > 0, Builds.advanceAnnouncement(context.live) { return true }
        if context.commands.step(d, in: doc, asAnnouncement: true) { return true }
        let last = context.live.announcement?.stamp
        guard continues(), go(d, from: announced) else { return false }
        if context.live.announcement?.stamp == last { context.commands.run(.clear(.announcements)) }
        return true
    }
    /// Shows the next (or previous) entry that has something to show.
    @discardableResult private func go(_ d: Int, from place: Place?) -> Bool {
        guard let p = place, let list = context.workspace.playlists.items.first(where: { $0.id == p.playlist }), var i = list.items.firstIndex(where: { $0.id == p.item }) else { return false }
        i += d
        while list.items.indices.contains(i) {
            let item = list.items[i], place = Place(playlist: list.id, item: item.id)
            if let url = context.locate(item) {
                guard case .presentation(_, let arrangement) = item.content else { play(item, at: place); return true }
                if let doc = opener(url, place, arrangement) {
                    let seq = doc.sequence()
                    if let at = d > 0 ? seq.firstIndex(where: \.cue.isEnabled) : seq.lastIndex(where: \.cue.isEnabled) {
                        let announces = doc.content.isAnnouncement
                        noteShown(announced: announces)
                        guard context.commands.show(cue: seq[at].cue.id, in: doc, position: at) else { return false }
                        detour = announces ? (doc.url, context.live.slide?.stamp) : nil
                        return true
                    }
                }
            }
            i += d
        }
        return false
    }
}
