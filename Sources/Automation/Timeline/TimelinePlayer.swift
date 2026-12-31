import Foundation
import Combine
import Core
import ProFormat

/// The time a timeline is at. It moves sixty times a second, so only what shows it watches it.
@MainActor final class Playhead: ObservableObject {
    @Published fileprivate(set) var position = 0.0
    /// Counts how often it was put somewhere instead of running there.
    @Published fileprivate(set) var jumps = 0
}

/// Plays one timeline at a time.
@MainActor final class TimelinePlayer: ObservableObject {
    @Published private(set) var timeline: Timeline?
    @Published private(set) var isPlaying = false
    let head = Playhead()
    private(set) var position: Double { get { head.position } set { if head.position != newValue { head.position = newValue }; stretch() } }
    /// Seconds there is room for on the strip: a recording goes on past the end.
    @Published private(set) var span = 10.0
    @Published var isRecording = false
    @Published private(set) var isFollowing = false
    let library: TimelineLibrary, undo = UndoHub()
    private let context: AppContext, recorder: ActionRecorder
    private var timer: Timer?, anchor = (time: 0.0, date: Date()), audioStarted = false, bag: Set<AnyCancellable> = []
    /// Replaced in tests so time can be moved by hand.
    var now: () -> Date = { Date() }
    var usesTimer = true

    init(_ c: AppContext, recorder: ActionRecorder) {
        context = c; self.recorder = recorder; library = TimelineLibrary(c.workspace)
        recorder.recorded = { [weak self] a in self?.record(a) }
        library.store.replaced.sink { [weak self] in self?.reload() }.store(in: &bag)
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
        show(library.find(d.url, id: d.content.id) ?? Timeline(path: library.key(d.url), presentationID: d.content.id))
    }
    private func show(_ t: Timeline) { pause(); isRecording = false; undo.lists.removeAllActions(); timeline = t; position = 0; stretch() }
    /// The whole list came from elsewhere, for example from a backup: goes on with what it holds for the same presentation.
    private func reload() {
        guard let t = timeline else { return }
        let new = library.store.items.first { $0.id == t.id } ?? library.find(library.url(t), id: t.presentationID) ?? Timeline(path: t.path, presentationID: t.presentationID)
        if new != t { show(new) }
    }
    private func stretch() {
        let reach = timeline?.reach ?? 10, room = position <= reach ? reach : position <= span ? max(span, reach) : (position * 1.2).rounded(.up)
        if span != room { span = room }
    }
    /// `key` for what is dragged or stepped: the same one again at once is still the same step of undo.
    func edit(_ name: String, as key: String? = nil, _ change: (inout Timeline) -> Void) {
        guard let old = timeline else { return }
        var t = old; change(&t); t.cues.sort { $0.time < $1.time }
        undo.change(name, as: key.map { "\(old.id)/\($0)" }, from: old, to: t) { [weak self] in self?.take($0) }
    }
    func add(_ c: Command, at time: Double) { undo.step { edit("Add cue") { $0.cues.append(TimelineCue(time: time, command: c)) } } }
    func change(_ id: UUID, _ name: String, as key: String? = nil, _ change: (inout TimelineCue) -> Void) { edit(name, as: key.map { "\($0) \(id)" }) { t in if let i = t.cues.firstIndex(where: { $0.id == id }) { change(&t.cues[i]) } } }
    func move(_ ids: Set<UUID>, by seconds: Double) { undo.step { edit("Move") { t in for i in t.cues.indices where ids.contains(t.cues[i].id) { t.cues[i].time = max(0, t.cues[i].time + seconds) } } } }
    func delete(_ ids: Set<UUID>) {
        guard let n = timeline?.cues.filter({ ids.contains($0.id) }).count, n > 0 else { return }
        undo.step { edit("Delete") { $0.cues.removeAll { ids.contains($0.id) } } }; context.postUndoable(n == 1 ? "Deleted a cue." : "Deleted \(n) cues.", by: undo)
    }
    /// The sound that plays along: it runs once from its beginning, whatever the bin says about the file.
    func setSound(_ i: MediaItem?, length: Double?) {
        var a = i; a?.id = UUID(); a?.inPoint = 0; a?.outPoint = nil; a?.playback = .stop
        undo.step { edit(i == nil ? "Remove sound" : "Add sound") { $0.audio = a; $0.audioLength = length } }
        if i == nil { context.postUndoable("Removed the sound.", by: undo) }
    }
    /// What a cue does, in words. Slides of its own presentation are found by identifier, so they survive a renamed file.
    func title(_ c: TimelineCue) -> String {
        if case .slide(_, let id) = c.command, let d = document, d.place(of: id) != nil { return Command.slide(presentation: d.url.path, cue: id).title(in: context, position: c.position) }
        return c.command.title(in: context, position: c.position)
    }
    private func take(_ t: Timeline) {
        guard let old = timeline, old.id == t.id else { return }
        timeline = t; library.save(t); stretch()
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
        if position >= t.end, !isRecording { position = 0; head.jumps += 1 }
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
        position = max(0, isRecording ? to : min(to, isPlaying ? t.end : t.reach)); fired = position; head.jumps += 1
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
        if t.loops { position = 0; head.jumps += 1; fired = 0; anchor = (0, now()); stopAudio(); startAudio() } else { pause(); position = t.end }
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
