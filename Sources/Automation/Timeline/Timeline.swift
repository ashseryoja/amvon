import Foundation
import Combine
import Core
import ProFormat

struct TimelineCue: Codable, Equatable, Identifiable, Sendable {
    var id = UUID(); var time: Double, command: Command
    /// Which occurrence of a slide, when an arrangement repeats its group.
    var position: Int?
    var isSlide: Bool { if case .slide = command { true } else { false } }
}
struct Timeline: Codable, Equatable, Identifiable, Sendable {
    var id = UUID()
    /// Path of the presentation, relative to the workspace when it is inside; its own identifier finds it again after a rename.
    var path: String, presentationID: String
    var cues: [TimelineCue] = [], audio: MediaItem?, audioLength: Double?, length: Double?
    var loops = false, followsTimecode = false, timecodeStart = 0.0
    /// Where it ends: as set, or after the sound and the last cue.
    var end: Double { length ?? max(audioLength ?? 0, (cues.map(\.time).max() ?? -2) + 2, 0) }
    var isEmpty: Bool { cues.isEmpty && audio == nil && !followsTimecode }
}

/// Timelines of all presentations, kept in the workspace so `.pro` files stay as they are.
@MainActor final class TimelineLibrary: ObservableObject {
    let store: Store<Timeline>
    private let root: String
    private var bag: Set<AnyCancellable> = []
    init(_ ws: Workspace) {
        store = Store(ws.root.appendingPathComponent("Settings/timelines.json")); root = ws.root.standardizedFileURL.path + "/"
        store.objectWillChange.sink { [weak self] _ in self?.objectWillChange.send() }.store(in: &bag)
    }
    func key(_ url: URL) -> String { let p = url.standardizedFileURL.path; return p.hasPrefix(root) ? String(p.dropFirst(root.count)) : p }
    func url(_ t: Timeline) -> URL { t.path.hasPrefix("/") ? URL(fileURLWithPath: t.path) : URL(fileURLWithPath: root + t.path) }
    func find(_ url: URL, id: String) -> Timeline? {
        let k = key(url)
        if let t = store.items.first(where: { $0.path == k }) { return t }
        // Renamed or moved: the old file is gone and the identifier inside is the same.
        guard !id.isEmpty, let i = store.items.firstIndex(where: { $0.presentationID == id && !FileManager.default.fileExists(atPath: self.url($0).path) }) else { return nil }
        store.items[i].path = k
        return store.items[i]
    }
    func save(_ t: Timeline) {
        if let i = store.items.firstIndex(where: { $0.id == t.id }) { if t.isEmpty { store.items.remove(at: i) } else if store.items[i] != t { store.items[i] = t } } else if !t.isEmpty { store.items.append(t) }
    }
}

/// Plays one timeline at a time.
@MainActor final class TimelinePlayer: ObservableObject {
    @Published private(set) var timeline: Timeline?
    @Published private(set) var isPlaying = false
    @Published private(set) var position = 0.0
    @Published var isRecording = false
    @Published private(set) var isFollowing = false
    let library: TimelineLibrary, undo = UndoManager()
    private let context: AppContext, recorder: ActionRecorder
    private var timer: Timer?, anchor = (time: 0.0, date: Date()), audioStarted = false, bag: Set<AnyCancellable> = []
    /// Replaced in tests so time can be moved by hand.
    var now: () -> Date = { Date() }
    var usesTimer = true

    init(_ c: AppContext, recorder: ActionRecorder) {
        context = c; self.recorder = recorder; library = TimelineLibrary(c.workspace)
        recorder.recorded = { [weak self] a in self?.record(a) }
        c.commands.performed.sink { [weak self] cmd in
            guard let self, self.isPlaying, !self.recorder.isMuted else { return }
            switch cmd {
            case .clearAll: self.pause()
            case .clearGroup(let id): if c.workspace.clearGroups.items.first(where: { $0.id == id })?.stopsTimelines == true { self.pause() }
            default: break
            }
        }.store(in: &bag)
    }

    // MARK: Choosing and editing
    var document: PresentationDocument? { timeline.flatMap { try? context.documents.document(library.url($0)) } }
    func open(_ url: URL) {
        guard let d = try? context.documents.document(url) else { return }
        if let t = timeline, library.url(t).standardizedFileURL == d.url { return }
        pause(); isRecording = false; undo.removeAllActions(); position = 0
        timeline = library.find(d.url, id: d.content.id) ?? Timeline(path: library.key(d.url), presentationID: d.content.id)
    }
    func edit(_ name: String, _ change: (inout Timeline) -> Void) {
        guard var t = timeline else { return }
        let old = t
        change(&t); t.cues.sort { $0.time < $1.time }
        guard t != old else { return }
        apply(t, name)
    }
    private func apply(_ t: Timeline, _ name: String) {
        guard let old = timeline else { return }
        undo.registerUndo(withTarget: self) { p in MainActor.assumeIsolated { p.apply(old, name) } }
        undo.setActionName(name); timeline = t; library.save(t)
        if old.audio != t.audio, isPlaying { stopAudio(); startAudio() }
    }
    private func record(_ a: ActionRecorder.Action) {
        guard isRecording, timeline != nil else { return }
        if case .timeline = a.command { return }
        edit("Record") { $0.cues.append(TimelineCue(time: self.position, command: a.command, position: a.position)) }
    }

    // MARK: Transport
    func handle(_ url: URL, play on: Bool) -> Bool {
        if !on { if let t = timeline, library.url(t).standardizedFileURL == url.standardizedFileURL { pause(); return true }; return false }
        guard let d = try? context.documents.document(url), let t = library.find(d.url, id: d.content.id), !t.cues.isEmpty || t.audio != nil else { return false }
        open(url); play(); return true
    }
    func play() {
        guard let t = timeline, !isPlaying, t.end > 0 || isRecording else { return }
        if position >= t.end, !isRecording { position = 0 }
        begin(); startAudio(); tick()
    }
    private func begin() {
        anchor = (position, now()); isPlaying = true; fired = position; catchUp()
        guard usesTimer else { return }
        timer?.invalidate(); timer = Timer(timeInterval: 1 / 60, repeats: true) { [weak self] _ in MainActor.assumeIsolated { self?.tick() } }
        RunLoop.main.add(timer!, forMode: .common)
    }
    func pause() {
        guard isPlaying else { return }
        timer?.invalidate(); timer = nil; isPlaying = false; isFollowing = false; stopAudio()
    }
    func seek(_ to: Double) {
        guard let t = timeline else { return }
        position = max(0, isRecording ? to : min(to, t.end)); fired = position
        guard isPlaying else { return }
        anchor = (position, now()); catchUp()
        if !isFollowing || audioStarted { stopAudio(); startAudio() }
    }
    /// Cues before this time have run or were skipped.
    private var fired = 0.0
    func tick() {
        guard isPlaying, let t = timeline else { return }
        var p = anchor.time + now().timeIntervalSince(anchor.date)
        // The sound is the clock people hear, so cues follow it rather than the computer's clock.
        if audioStarted, ownsAudio, let s = context.playback?.playback(.audio), s.isPlaying, abs(s.position - p) < 1.5 { p = max(position, s.position); anchor = (p, now()) }
        position = p
        run(t.cues.filter { $0.time >= fired && $0.time < p })
        fired = max(fired, p)
        guard isPlaying, !isRecording, !isFollowing, p >= t.end else { return }
        run(t.cues.filter { $0.time >= fired })
        guard isPlaying else { return }
        if t.loops { position = 0; fired = 0; anchor = (0, now()); stopAudio(); startAudio() } else { pause(); position = t.end }
    }
    /// Shows the slide that belongs here when playing starts in the middle.
    private func catchUp() {
        guard position > 0, let c = timeline?.cues.last(where: { $0.isSlide && $0.time < position }), case .slide(_, let id) = c.command else { return }
        if [context.live.slide, context.live.announcement].contains(where: { $0?.cueID == id && (c.position == nil || $0?.index == c.position) }) { return }
        run([c])
    }
    private func run(_ cues: [TimelineCue]) {
        guard !cues.isEmpty else { return }
        let was = recorder.isMuted; recorder.isMuted = true; defer { recorder.isMuted = was }
        for c in cues {
            // Its own slides are found by identifier, so they survive a renamed file.
            if case .slide(_, let id) = c.command, let d = document, d.content.cue(id) != nil { context.commands.show(cue: id, in: d, position: c.position) } else { context.commands.run(c.command) }
        }
    }
    private var ownsAudio: Bool { timeline?.audio != nil && context.live.audio?.item.id == timeline?.audio?.id }
    private func startAudio() {
        guard var a = timeline?.audio, position < timeline?.audioLength ?? .infinity else { return }
        a.playback = .stop; a.inPoint = position
        // Not `Command.audio`: for a track that is also in the bin it would use the bin's start, end and repeat.
        context.live.audio = LiveMedia(a); audioStarted = true
    }
    private func stopAudio() {
        guard audioStarted else { return }
        audioStarted = false
        let was = recorder.isMuted; recorder.isMuted = true; defer { recorder.isMuted = was }
        if ownsAudio { context.commands.run(.clear(.audio)) }
    }

    // MARK: Timecode
    /// Follows outside time: jumps when it jumps, waits when it stops.
    func follow(_ time: Double?) {
        guard let time else { if isFollowing { pause() }; return }
        guard !isPlaying || isFollowing, !isRecording else { return }
        func covers(_ t: Timeline) -> Bool { t.followsTimecode && time >= t.timecodeStart && time <= t.timecodeStart + t.end }
        // A whole show can run from one timecode: whichever timeline has this moment takes over.
        if timeline.map(covers) != true {
            guard let other = library.store.items.first(where: { covers($0) && FileManager.default.fileExists(atPath: library.url($0).path) }) else { if isFollowing { pause() }; return }
            open(library.url(other))
        }
        guard let t = timeline, covers(t) else { return }
        let at = time - t.timecodeStart
        if !isPlaying { position = at; isFollowing = true; begin(); startAudio(); tick(); return }
        let off = at - (anchor.time + now().timeIntervalSince(anchor.date))
        if abs(off) > 0.5 { seek(at) } else if abs(off) > 0.02, !audioStarted { anchor = (anchor.time + off * 0.2, anchor.date) }
    }
}
