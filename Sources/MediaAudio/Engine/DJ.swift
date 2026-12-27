import Foundation
import Core

/// Runs the playlists of the DJ panel: one press starts a track, and what happens afterwards follows from the rules of its playlist.
/// Everything it plays goes through `live.audio` like any other sound, so the transport, clearing and the outputs need not know about it.
@MainActor final class DJ: ObservableObject {
    /// Music that was interrupted. It stays loaded, so it goes on from exactly where it stopped.
    struct Held { let playback: MediaPlayback, playlist: UUID?, plays: Bool }
    /// How the change of `live.audio` that follows should sound.
    struct Plan {
        var stamp: UUID?
        var fadeOut: Double
        var fadeIn = 0.0
        var holds = false
        var returning: MediaPlayback?
        var plays = true
        var place: Double?
    }

    /// The playlist that plays now, and the music waiting for it to finish.
    @Published private(set) var current: UUID?
    @Published private(set) var held: Held?
    private unowned let engine: MediaEngine
    private var expected: Plan?
    private var last: [UUID: UUID] = [:], places: [UUID: (track: UUID, position: Double)] = [:], history: [UUID] = [], broken: Set<UUID> = []
    init(_ e: MediaEngine) { engine = e }

    private var library: MediaLibrary { engine.library }
    private func list(_ id: UUID?) -> MediaPlaylist? { id.flatMap { id in library.all.first { $0.id == id && $0.dj != nil } } }
    private var rules: DJRules? { list(current)?.dj }
    private var isAlive: Bool { guard let s = engine.sound else { return false }; if case .failed = s.phase { return false }; return s.phase != .ended }

    // MARK: What the keys and buttons do
    /// One key does it all: it starts the playlist, and pressed again it puts an end to it.
    @discardableResult func press(_ id: UUID) -> Bool {
        guard let l = list(id), let r = l.dj else { return false }
        if current == id, isAlive {
            if engine.sound?.phase == .paused { return engine.perform(.play, on: .audio) }
            if r.again == .another { return start(id) }
            r.ending == .back ? goBack() : stop(); return true
        }
        if held?.playlist == id { goBack(); return true }
        return start(id)
    }
    /// Plays a track, chosen by the playlist unless one is given.
    @discardableResult func start(_ id: UUID, track: UUID? = nil) -> Bool {
        guard let l = list(id), let r = l.dj else { return false }
        broken = []
        remember()
        var place = track == nil && r.resumes ? places[id] : nil
        if let p = place, !l.items.contains(where: { $0.id == p.track && !engine.catalog.isMissing($0) }) { place = nil }
        // A playlist that plays on in order starts at the top; the others go on to the track after the last one.
        let after = r.ending == .next && l.shuffles != true ? nil : last[id]
        guard let t = (track ?? place?.track).flatMap({ t in l.items.first { $0.id == t } }) ?? library.pick(from: l, after: after, wraps: true) else {
            engine.post(l.items.isEmpty ? "“\(l.name)” has no tracks yet." : "“\(l.name)” cannot play: its files were not found.", button: l.items.isEmpty ? nil : "Find files…") { [weak engine] in engine?.locateAll() }
            return true
        }
        // Only what plays on by itself comes back: one interruption after another returns to the music before the first.
        let interrupts = r.ending == .back, wasInterruption = held != nil
        let holds = interrupts && !wasInterruption && isAlive && current != id
        begin(t, l, Plan(fadeOut: r.fade, fadeIn: r.ending == .next ? r.fade : 0, holds: holds, place: place?.position), keepsHeld: interrupts)
        return true
    }
    /// The next track of the playlist that plays.
    func step(_ d: Int) {
        guard let l = list(current), let r = l.dj else { return }
        broken = []
        if d < 0 {
            guard history.count > 1, let t = l.items.first(where: { $0.id == history[history.count - 2] }) else { engine.sound.map { $0.seek($0.inPoint) }; return }
            history.removeLast(2)
            begin(t, l, Plan(fadeOut: r.fade), keepsHeld: true)
        } else if let t = library.pick(from: l, after: last[l.id], wraps: true) { begin(t, l, Plan(fadeOut: r.fade), keepsHeld: true) }
    }
    /// Ends what plays and lets the music from before go on.
    func goBack(fadeOut: Double? = nil) {
        guard let h = held else { return stop(fadeOut: fadeOut) }
        let r = rules, fade = r?.fade ?? 1
        held = nil; history = []
        var over = h.playback.phase == .ended
        if case .failed = h.playback.phase { over = true }
        if over {
            // It reached its end while it was fading away: its playlist simply goes on.
            engine.drop(h.playback)
            guard h.plays, let l = list(h.playlist), let next = library.pick(from: l, after: last[l.id], wraps: l.repeats == true) else { return stop(fadeOut: fadeOut) }
            return begin(next, l, Plan(fadeOut: fadeOut ?? fade, fadeIn: fade), keepsHeld: false)
        }
        var item = library.item(h.playback.item.id) ?? h.playback.item
        item.path = h.playback.item.path
        var m = LiveMedia(item); m.stamp = h.playback.stamp
        current = h.playlist
        change(to: m, Plan(stamp: m.stamp, fadeOut: fadeOut ?? fade, fadeIn: fade, returning: h.playback, plays: h.plays))
    }
    /// Fades everything out, including music that waits.
    func stop(fadeOut: Double? = nil) {
        guard engine.sound != nil || held != nil else { return }
        remember()
        let fade = fadeOut ?? rules?.fade ?? engine.settings.value.fadeOut
        letGo(); current = nil; history = []
        change(to: nil, Plan(stamp: nil, fadeOut: fade))
    }

    // MARK: What the engine asks
    /// The plan for a change this class makes. Any other change means that something else took over the sound.
    func plan(for new: LiveMedia?) -> Plan? {
        if let e = expected, e.stamp == new?.stamp { return e }
        remember(); letGo()
        if current != nil { current = nil }
        history = []
        return nil
    }
    func prepare(_ p: MediaPlayback, _ plan: Plan) {
        guard let r = rules else { return }
        p.level = r.volume; p.longest = r.longest; p.follows = .next
        p.lead = { [weak self, weak p] in
            guard let self, let p, let r = self.rules else { return 0 }
            // The end sounds like the beginning: while the track fades away, the music that waits is already coming back.
            return r.ending == .next ? r.crossfade : p.isCut || (r.ending == .back && self.held?.plays == true) ? r.fade : 0
        }
        if let t = plan.place { p.seek(t) }
    }
    /// A track is over, or for the crossfade is about to be. True when something else takes over.
    func ended(_ p: MediaPlayback, early: Bool) -> Bool {
        let l = list(current), r = l?.dj
        if r?.ending == .next, let l, let r {
            if let t = library.pick(from: l, after: p.item.id, wraps: l.repeats == true) { begin(t, l, Plan(fadeOut: r.crossfade, fadeIn: r.crossfade), keepsHeld: true); return true }
            if early { return false }
        }
        // Changing what is on air while the player reports its end would come too early for it.
        // A short track gives less time than the fade takes, and must be silent before its file is over.
        if early { goBack(fadeOut: min(r?.fade ?? 1, p.remaining ?? 0)); return true }
        DispatchQueue.main.async { [weak self] in if let self, self.engine.sound === p { self.goBack(fadeOut: 0) } }
        return false
    }
    /// A track that cannot be played must not leave a silence: another one takes its place.
    func changed(_ p: MediaPlayback) {
        if p.phase == .playing { broken = [] }
        guard case .failed = p.phase, current != nil else { return }
        broken.insert(p.item.id)
        DispatchQueue.main.async { [weak self] in
            guard let self, self.engine.sound === p, let l = self.list(self.current), let r = l.dj else { return }
            if let t = self.library.pick(from: l, after: p.item.id, skipping: self.broken, wraps: true) { self.begin(t, l, Plan(fadeOut: 0, fadeIn: r.ending == .next ? r.fade : 0), keepsHeld: true) } else { self.goBack(fadeOut: 0) }
        }
    }
    /// Changed rules are heard at once.
    func listsChanged(_ lists: [MediaPlaylist]) {
        func rules(_ id: UUID?) -> DJRules? { id.flatMap { id in lists.first { $0.id == id }?.dj } }
        if let s = engine.sound, let r = rules(current) { s.level = r.volume; s.longest = r.longest }
        if let h = held {
            if let r = rules(h.playlist) { h.playback.level = r.volume; h.playback.longest = r.longest }
            if var i = lists.lazy.flatMap(\.items).first(where: { $0.id == h.playback.item.id }) { i.path = h.playback.item.path; if i != h.playback.item { h.playback.update(i) } }
        }
    }

    // MARK: Steps
    private func begin(_ track: MediaItem, _ l: MediaPlaylist, _ plan: Plan, keepsHeld: Bool) {
        var t = track, plan = plan
        guard let u = engine.catalog.url(t) else {
            engine.post("“\(t.name)” was not found.", button: "Locate…") { [weak engine] in engine?.locate(t.id) }
            engine.catalog.refresh([t]); return
        }
        t.path = u.path
        if plan.holds, let s = engine.sound { held = Held(playback: s, playlist: current, plays: s.isPlaying) } else if !keepsHeld { letGo() }
        if current != l.id { history = [] }
        history = Array((history + [t.id]).suffix(50))
        library.markPlayed(t.id, in: l.id); last[l.id] = t.id
        current = l.id
        let m = LiveMedia(t); plan.stamp = m.stamp
        change(to: m, plan)
    }
    private func change(to m: LiveMedia?, _ plan: Plan) {
        expected = plan; defer { expected = nil }
        engine.context.live.audio = m
    }
    private func letGo() {
        guard let h = held else { return }
        if let id = h.playlist, h.playback.phase != .ended { places[id] = (h.playback.item.id, h.playback.position) }
        held = nil; engine.drop(h.playback)
    }
    /// Keeps the place of a playlist that is about to be left.
    private func remember() { if let id = current, isAlive, let s = engine.sound { places[id] = (s.item.id, s.position) } }
}
