import AppKit
import AVFoundation
import Combine
import Core
import Render
import ProFormat

/// What the transport shows for one layer.
/// The running time of a lane, apart from everything else: it changes ten times a second.
@MainActor final class LaneClock: ObservableObject { @Published var position = 0.0 }
@MainActor final class TransportLane: ObservableObject {
    let clock = LaneClock()
    let layer: OutputLayer
    @Published var item: MediaItem?
    var position: Double { get { clock.position } set { clock.position = newValue } }
    @Published var duration: Double?
    @Published var end = 0.0
    @Published var phase = MediaPlayback.Phase.paused
    /// Name of what comes back when this item is over.
    @Published var back: String?
    init(_ l: OutputLayer) { layer = l }
    var isPlaying: Bool { phase == .playing || phase == .loading }
    var remaining: Double? { duration == nil ? nil : max(0, end - position) }
    var nextMarker: MediaMarker? { item?.settings.markers.filter { $0.time > position + 0.05 }.min { $0.time < $1.time } }
}

/// Owns everything that plays. Follows `LiveState`, so slides, macros, the network and the bins all work the same way.
@MainActor final class MediaEngine: NSObject, ObservableObject, MediaSurfaceProvider, PlaybackController {
    let context: AppContext, settings: SettingsBox, catalog: MediaCatalog, library: MediaLibrary, recorder: Recorder
    let video = TransportLane(.media), audio = TransportLane(.audio), announcements = TransportLane(.announcements)
    /// The web page on air.
    let web = TransportLane(.videoInput)
    private(set) lazy var browser = Browser(self)
    let outputs = AudioDevices(), devices = CaptureDevices(), bus = AudioBus()
    /// For NDI signals that carry sound.
    private(set) lazy var liveSound = LiveSound(bus.live ?? bus)
    /// Tracks chosen to play right after the current one, whatever its own end or the rules of its playlist say.
    @Published private(set) var upNext: [UUID] = [] { didSet { followQueue() } }
    /// Item shown in the inspector.
    @Published var inspected: UUID?
    /// Playlists that start with one key and give way to each other.
    private(set) lazy var dj = DJ(self)

    private(set) var picture: MediaPlayback?, sound: MediaPlayback?
    /// The picture or video of the announcements. It runs beside the main one.
    private(set) var announced: MediaPlayback?
    private var leaving: [MediaPlayback] = []
    /// What was on the main picture and on the announcements before.
    private var before: [OutputLayer: Before] = [:]
    /// An item that ended is starting the one after it.
    private var movesOn = false
    private var sessions: [UUID: InputSession] = [:], sessionUsers: [UUID: Int] = [:], liveInput: UUID?
    private let clock = FrameClock(), silent: Bool
    var isSilent: Bool { silent }
    private var bag: Set<AnyCancellable> = [], restart = false, lastPublish = 0.0, previews: [ObjectIdentifier: MediaPlayback] = [:]

    init(_ c: AppContext, silent: Bool = false, cacheFolder: URL? = nil) {
        context = c; self.silent = silent
        settings = SettingsBox(c.workspace); catalog = MediaCatalog(c, cacheFolder: cacheFolder)
        library = MediaLibrary(c, settings: settings, catalog: catalog); recorder = Recorder(context: c, bus: bus)
        super.init()
        let live = c.live
        live.mediaTransition = settings.value.transition
        // These arrive just before the value changes, so players are ready when the outputs ask for their layers.
        live.$media.dropFirst().sink { [weak self] in self?.pictureChanged($0, \.picture) }.store(in: &bag)
        live.$announcementMedia.dropFirst().sink { [weak self] in self?.pictureChanged($0, \.announced) }.store(in: &bag)
        live.$audio.dropFirst().sink { [weak self] in self?.soundChanged($0) }.store(in: &bag)
        live.$videoInput.dropFirst().removeDuplicates().sink { [weak self] in self?.inputChanged($0) }.store(in: &bag)
        live.$mediaTransition.dropFirst().removeDuplicates().sink { [weak self] in self?.settings.value.transition = $0 }.store(in: &bag)
        c.workspace.media.$items.dropFirst().sink { [weak self] in self?.binChanged($0) }.store(in: &bag)
        c.didShow.sink { [weak self] in self?.shown($0.1, \.slide, \.media); self?.shown($0.1, \.announcement, \.announcementMedia) }.store(in: &bag)
        settings.$value.dropFirst().sink { [weak self] in self?.applySettings($0) }.store(in: &bag)
        outputs.$outputs.dropFirst().receive(on: DispatchQueue.main).sink { [weak self] _ in self?.deviceListChanged() }.store(in: &bag)
        NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification).sink { [weak self] _ in MainActor.assumeIsolated { guard let self else { return }; self.catalog.refresh(self.library.all.flatMap(\.items)) } }.store(in: &bag)
        // An import adds hundreds of files at once; the count of missing ones covers them all, not only those scrolled into view.
        c.workspace.media.$items.debounce(for: .milliseconds(200), scheduler: DispatchQueue.main).sink { [weak self] l in MainActor.assumeIsolated { l.flatMap(\.items).forEach { self?.catalog.want($0) } } }.store(in: &bag)
        recorder.onError = { [weak self] in self?.post($0) }
        recorder.beforeFrame = { [weak self] in self?.frame($0) }
        clock.onFrame = { [weak self] in self?.frame($0) }; clock.onTick = { [weak self] in self?.tick($0) }
        c.commands.register { [weak self] in self?.handle($0) ?? false }
        if live.media != nil { pictureChanged(live.media, \.picture) }
        if live.announcementMedia != nil { pictureChanged(live.announcementMedia, \.announced) }
        if live.audio != nil { soundChanged(live.audio) }
        if live.videoInput != nil { inputChanged(live.videoInput) }
    }

    func post(_ text: String, error: Bool = true, button: String? = nil, action: (() -> Void)? = nil) { context.ui.notices.post(text, isError: error, button: button, action: action) }

    // MARK: Commands
    /// Plays from the bin. Clicking what already plays starts it again.
    func play(_ i: MediaItem) {
        restart = true; defer { restart = false }
        switch i.kind { case .audio: context.commands.run(.audio(i)); case .input: context.commands.run(.videoInput(i.id)); default: context.commands.run(.media(i)) }
    }
    private func handle(_ c: Command) -> Bool {
        let live = context.live
        switch c {
        case .media(let m), .audio(let m):
            var r = library.resolved(m)
            if r.kind == .input { live.videoInput = r.id; return true }
            guard let u = catalog.url(r) else {
                // What is on air stays there: an empty screen would be worse than the old picture.
                post("“\(r.name)” was not found, so nothing changed on screen.", button: library.item(r.id) == nil ? nil : "Locate…") { [weak self] in self?.locate(r.id) }
                catalog.refresh([r]); return true
            }
            r.path = u.path
            if r.kind == .audio {
                // A track of a DJ playlist keeps the rules of its playlist, wherever it was started.
                if r.id == m.id, let p = library.playlist(of: r.id), p.dj != nil { return dj.start(p.id, track: r.id) }
                live.audio = LiveMedia(r); return true
            }
            // A slide of the announcements brings its picture to their layer.
            let announces = context.commands.isAnnouncing, place: ReferenceWritableKeyPath<LiveState, LiveMedia?> = announces ? \.announcementMedia : \.media
            if !restart, !r.isForeground, let now = live[keyPath: place], now.item.path == r.path, let p = announces ? announced : picture, p.phase == .playing || p.phase == .loading {
                // Every slide of a song may carry the same background. It keeps running.
                if now.item != r { live[keyPath: place]?.item = r }
                return true
            }
            // The same background was only waiting for a video to end: it goes on where it was.
            let layer: OutputLayer = announces ? .announcements : .media
            if !restart, !r.isForeground, !r.leavesAtEnd, let b = before[layer], b.playback != nil, b.media.item.path == r.path {
                before[layer]?.media.item = r
                if goBack(on: layer) { return true }
            }
            live[keyPath: place] = LiveMedia(r)
            // The web page lies above it and would hide it.
            if !announces, live.videoInput == Browser.id { live.videoInput = nil }
            // Something shown for its own sake replaces the words.
            if r.isForeground { if announces { live.announcement = nil } else { live.slide = nil } }
            return true
        case .videoInput(Browser.id): browser.show(); return true
        case .videoInput(let id):
            guard library.inputs.contains(where: { $0.id == id }) else { post("This video input is no longer in the list."); return true }
            live.videoInput = id; return true
        case .playlist(let id, let how): return how == .press ? dj.press(id) : dj.start(id)
        case .record(let on):
            if on { do { try recorder.start(settings.value.recording) } catch { post(error.localizedDescription) } } else { Task { await stopRecording() } }
            return true
        default: return false
        }
    }
    func stopRecording() async {
        guard let u = await recorder.stop() else { return }
        post("Recording saved as “\(u.lastPathComponent)”.", error: false, button: "Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([u]) }
    }
    /// A slide takes over from something that was shown for its own sake, unless the slide brought it.
    private func shown(_ cue: ProCue, _ slide: KeyPath<LiveState, LiveSlide?>, _ media: ReferenceWritableKeyPath<LiveState, LiveMedia?>) {
        guard context.live[keyPath: slide]?.cueID == cue.id, !cue.actions.contains(where: { $0.media != nil && $0.isEnabled }) else { return }
        if media == \.media, context.live.videoInput == Browser.id { context.live.videoInput = nil }
        let layer: OutputLayer = media == \.announcementMedia ? .announcements : .media
        if before[layer]?.media.item.isForeground == true { forget(layer) }
        if context.live[keyPath: media]?.item.isForeground == true, !goBack(on: layer) { context.live[keyPath: media] = nil }
    }

    // MARK: Following what is on air
    var pictureFade: Double { let t = context.live.mediaTransition; return t.kind == .cut ? 0 : max(0, t.duration) }
    /// `place` is the main picture or the one of the announcements.
    private func pictureChanged(_ new: LiveMedia?, _ place: ReferenceWritableKeyPath<MediaEngine, MediaPlayback?>) {
        let old = self[keyPath: place], d = pictureFade, layer: OutputLayer = place == \.announced ? .announcements : .media
        if let new, new.stamp == old?.stamp { old?.update(new.item); publish(force: true); return }
        let back = before[layer].flatMap { $0.media.stamp == new?.stamp ? $0 : nil }
        if back != nil { before[layer] = nil; old.map { retire($0, over: $0.item.settings.fadeOut ?? d, visible: d) } } else { replace(old, by: new, on: layer, over: d) }
        guard let new else { self[keyPath: place] = nil; publish(force: true); return }
        if let back, let p = back.playback {
            self[keyPath: place] = p
            p.update(new.item); p.fade(to: 1, over: new.item.settings.fadeIn ?? d); if back.plays, p.phase != .ended { p.play() }
            clock.run(true); publish(force: true); return
        }
        let p = make(new, volume: settings.value.masterVolume)
        p.lead = { [weak self] in self?.pictureFade ?? 0 }
        p.isAnnounced = place == \.announced
        if let back { p.seek(back.position); if !back.plays { p.pause() } }
        self[keyPath: place] = p
        begin(p, fadeIn: new.item.settings.fadeIn ?? d, still: d < 0.2)
    }
    /// Something else comes onto a layer: keeps what has to come back and lets the rest go.
    private func replace(_ old: MediaPlayback?, by new: LiveMedia?, on layer: OutputLayer, over d: Double) {
        func go(_ p: MediaPlayback) { retire(p, over: p.item.settings.fadeOut ?? d, visible: d) }
        guard let old, let new else { old.map(go); forget(layer); return }
        var passes = movesOn || old.item.leavesAtEnd || old.item.id == new.item.id
        if case .failed = old.phase { passes = true }
        // Nobody wants to come back to something that was itself only passing through, so what was there earlier stays the one.
        if passes { go(old) } else { forget(layer); before[layer] = Before(old) }
        guard let kept = before[layer]?.playback else { return }
        if new.item.leavesAtEnd {
            guard kept === old else { return }
            let fade = kept.item.settings.fadeOut ?? d
            kept.fade(to: 0, over: fade)
            // It runs on under the transition and then waits.
            DispatchQueue.main.asyncAfter(deadline: .now() + max(d, fade) + 0.15) { [weak self, weak kept] in if let kept, self?.before[layer]?.playback === kept { kept.pause() } }
        } else {
            // Its place is enough: the new item stays, unless somebody decides otherwise while it runs.
            before[layer]?.position = kept.position; before[layer]?.playback = nil
            if kept === old { go(kept) } else { drop(kept) }
        }
    }
    private func forget(_ layer: OutputLayer) { let b = before.removeValue(forKey: layer); b?.playback.map(drop) }
    /// Ends what is on a layer and lets the picture or video from before go on. False when there is none.
    @discardableResult func goBack(on layer: OutputLayer) -> Bool {
        guard var m = before[layer]?.media, layer == .media || layer == .announcements else { return false }
        if case .failed = before[layer]?.playback?.phase { return false }
        if before[layer]?.playback == nil, catalog.url(m.item) == nil { return false }
        if var i = library.item(m.item.id) { i.path = m.item.path; i.isForeground = m.item.isForeground; m.item = i }
        if layer == .media { context.live.media = m } else { context.live.announcementMedia = m }
        return true
    }
    private func soundChanged(_ new: LiveMedia?) {
        if let new, new.stamp == sound?.stamp { sound?.update(new.item); publish(force: true); return }
        let s = settings.value, old = sound, crossing = old != nil && old?.phase != .ended && new != nil, plan = dj.plan(for: new)
        // Music that comes back later only falls silent and waits where it is.
        if let old, plan?.holds == true { old.fade(to: 0, over: plan!.fadeOut) { [weak old] in old?.pause() } }
        else { old.map { retire($0, over: $0.item.settings.fadeOut ?? plan?.fadeOut ?? (new == nil ? s.fadeOut : s.crossfade), visible: 0) } }
        guard let new else { sound = nil; publish(force: true); return }
        if let back = plan?.returning {
            sound = back; followQueue()
            back.update(new.item); back.fade(to: 1, over: plan!.fadeIn); if plan!.plays { back.play() }
            clock.run(true); publish(force: true); return
        }
        let p = make(new, volume: s.masterVolume)
        p.lead = { [weak self] in self?.settings.value.crossfade ?? 0 }
        if let plan { dj.prepare(p, plan) }
        sound = p; followQueue()
        begin(p, fadeIn: new.item.settings.fadeIn ?? plan?.fadeIn ?? (crossing ? s.crossfade : s.fadeIn), still: false)
    }
    /// Releases music that was waiting and will not come back.
    func drop(_ p: MediaPlayback) { retire(p, over: p.isPlaying ? 0.3 : 0, visible: 0) }
    private func make(_ m: LiveMedia, volume: Double) -> MediaPlayback {
        let p = MediaPlayback(m, bus: bus, silent: silent)
        p.master = volume; p.device = outputDevice
        p.onChange = { [weak self, weak p] in guard let self, let p else { return }; self.changed(p) }
        p.onEnd = { [weak self, weak p] early in guard let self, let p else { return false }; return self.ended(p, early: early) }
        p.onMarker = { [weak self] m in if let c = m.command { self?.context.commands.run(c) } }
        return p
    }
    private func begin(_ p: MediaPlayback, fadeIn: Double, still: Bool) {
        p.fade(from: fadeIn > 0.01 ? 0 : 1, to: 1, over: fadeIn)
        clock.run(true)
        p.load(catalog.url(p.item), stillNow: still)
        publish(force: true)
    }
    /// Lets the old item run on under the transition, then releases it.
    private func retire(_ p: MediaPlayback, over d: Double, visible: Double) {
        p.onEnd = { _ in false }; p.onMarker = { _ in }
        leaving.append(p)
        p.fade(to: 0, over: d)
        DispatchQueue.main.asyncAfter(deadline: .now() + max(d, visible) + 0.15) { [weak self] in p.stop(); self?.leaving.removeAll { $0 === p } }
    }
    private func changed(_ p: MediaPlayback) {
        if case .failed(let why) = p.phase, p === picture || p === sound || p === announced {
            post("“\(p.item.name)” cannot be played. \(why)", button: library.item(p.item.id) == nil ? nil : "Locate…") { [weak self] in self?.locate(p.item.id) }
            catalog.refresh([p.item])
        }
        if p === sound { dj.changed(p) }
        publish(force: true)
    }
    private func ended(_ p: MediaPlayback, early: Bool) -> Bool {
        guard p === picture || p === sound || p === announced else { return false }
        if p === sound, playQueued() { return true }
        if p === sound, dj.current != nil { return dj.ended(p, early: early) }
        if p.item.playback == .next {
            if let n = library.next(after: p.item.id), n.id != p.item.id || !early { movesOn = true; defer { movesOn = false }; if p === announced { context.commands.announcing { play(n) } } else { play(n) }; return true }
        }
        guard !early else { return false }
        if p === sound { DispatchQueue.main.async { [weak self] in if self?.sound === p { self?.context.live.audio = nil } } }
        else if p.item.settings.clearsAtEnd {
            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                if self.picture === p, !self.goBack(on: .media) { self.context.live.media = nil } else if self.announced === p, !self.goBack(on: .announcements) { self.context.live.announcementMedia = nil }
            }
        }
        return false
    }
    /// Edits in the bin reach what is on air at once.
    private func binChanged(_ lists: [MediaPlaylist]) {
        let live = context.live
        func fresh(_ m: LiveMedia?) -> MediaItem? {
            guard let m, var i = lists.lazy.flatMap(\.items).first(where: { $0.id == m.item.id }) else { return nil }
            i.path = m.item.path; i.isForeground = m.item.isForeground
            return i == m.item ? nil : i
        }
        if let i = fresh(live.media) { live.media?.item = i }
        if let i = fresh(live.announcementMedia) { live.announcementMedia?.item = i }
        if let i = fresh(live.audio) { live.audio?.item = i }
        dj.listsChanged(lists)
        if !upNext.isEmpty { let there = Set(lists.flatMap(\.items).map(\.id)); if !upNext.allSatisfy(there.contains) { upNext.removeAll { !there.contains($0) } } }
        for i in lists.flatMap(\.items) where i.kind == .input { sessions[i.id]?.update(i) }
    }

    // MARK: Pictures for outputs
    func makeLayer(for media: LiveMedia) -> CALayer? {
        guard let p = [picture, announced].compactMap({ $0 }).first(where: { $0.stamp == media.stamp }) ?? leaving.first(where: { $0.stamp == media.stamp }) else { return nil }
        return p.feed.makeLayer(holding: pictureFade < 0.2 ? leaving.last { $0.isAnnounced == p.isAnnounced && $0.feed.shown != nil }?.feed.shown : nil)
    }
    func makeLayer(forInput id: UUID) -> CALayer? {
        let l = sessions[id]?.feed.makeLayer()
        // A page of another shape leaves room at its sides. The background must not look through there.
        if id == Browser.id { l?.backgroundColor = .black }
        return l
    }
    func isInFront(input id: UUID) -> Bool { id == Browser.id }

    // MARK: Video inputs
    private func inputChanged(_ id: UUID?) {
        guard id != liveInput else { return }
        if let old = liveInput { let d = pictureFade; release(input: old, after: d + 0.15) }
        liveInput = id
        if let id, let s = hold(input: id) { s.setLevel(settings.value.masterVolume) }
    }
    /// Starts an input, or joins it when it already runs. Balance with `release(input:)`.
    @discardableResult func hold(input id: UUID) -> InputSession? {
        guard let i = id == Browser.id ? Browser.item : library.inputs.first(where: { $0.id == id }) else { return nil }
        sessionUsers[id, default: 0] += 1
        if let s = sessions[id] { return s }
        let s = InputSession(i, bus: bus, silent: silent)
        s.device = outputDevice; s.setLevel(0); sessions[id] = s
        s.$phase.dropFirst().sink { [weak self] p in
            guard let self, case .failed(let why) = p else { return }
            self.post(why)
            // Take a dead input off the air so the layers below show again.
            DispatchQueue.main.async { if self.context.live.videoInput == id { self.context.live.videoInput = nil } }
        }.store(in: &bag)
        Task { await s.start() }
        return s
    }
    func release(input id: UUID, after d: Double = 0) {
        DispatchQueue.main.asyncAfter(deadline: .now() + d) { [weak self] in
            guard let self, let n = self.sessionUsers[id] else { return }
            if n > 1 { self.sessionUsers[id] = n - 1; if self.liveInput != id { self.sessions[id]?.setLevel(0) }; return }
            self.sessionUsers[id] = nil; self.sessions.removeValue(forKey: id)?.stop()
        }
    }
    func session(_ id: UUID) -> InputSession? { sessions[id] }

    // MARK: Previews
    /// A silent copy for the inspector. Release it with `endPreview`.
    func preview(_ i: MediaItem) -> MediaPlayback {
        let p = MediaPlayback(LiveMedia(i), bus: nil, silent: true, autoplay: false)
        previews[ObjectIdentifier(p)] = p; clock.run(true); p.load(catalog.url(i)); return p
    }
    func endPreview(_ p: MediaPlayback) { p.stop(); previews[ObjectIdentifier(p)] = nil }

    // MARK: Transport
    private func playing(_ l: OutputLayer) -> MediaPlayback? { switch l { case .media: picture; case .audio: sound; case .announcements: announced; default: nil } }
    func playback(_ layer: OutputLayer) -> PlaybackStatus? {
        if layer == .videoInput, web.item != nil, let d = web.duration { return PlaybackStatus(position: web.position, duration: d, isPlaying: web.isPlaying) }
        guard let p = playing(layer), !p.isStill else { return nil }
        if case .failed = p.phase { return nil }
        return PlaybackStatus(position: p.position, duration: p.duration, isPlaying: p.isPlaying)
    }
    @discardableResult func perform(_ action: PlaybackAction, on layer: OutputLayer) -> Bool {
        if layer == .videoInput { return browser.perform(action) }
        guard let p = playing(layer) else { return false }
        if case .failed = p.phase { return false }
        switch action {
        case .play: p.play()
        case .pause: p.pause()
        case .toggle: p.isPlaying ? p.pause() : p.play()
        case .seek(let t): guard !p.isStill, t.isFinite else { return false }; p.seek(t)
        case .skip(let d): guard !p.isStill, d.isFinite else { return false }; p.seek(max(p.inPoint, min(p.position + d, p.outPoint - 0.05)))
        }
        publish(force: true)
        return true
    }
    func jumpToLast(_ seconds: Double, on layer: OutputLayer) { if layer == .videoInput { if let d = web.duration { browser.perform(.seek(d - seconds)) } } else if let p = playing(layer), p.duration != nil { p.seek(max(p.inPoint, p.outPoint - seconds)); publish(force: true) } }
    func jumpToNextMarker(on layer: OutputLayer) { if let p = playing(layer), let m = p.item.settings.markers.filter({ $0.time > p.position + 0.05 }).min(by: { $0.time < $1.time }) { p.seek(m.time); publish(force: true) } }
    func step(_ d: Int, on layer: OutputLayer) {
        guard let p = playing(layer) else { return }
        // Like on any player: back first returns to the start of the track.
        if d < 0, p.position - p.inPoint > 3 { p.seek(p.inPoint); return }
        if d > 0, layer == .audio, playQueued() { return }
        if layer == .audio, dj.current != nil { dj.step(d); return }
        if let n = library.next(after: p.item.id, step: d) { if p === announced { context.commands.announcing { play(n) } } else { play(n) } }
    }

    // MARK: After this track
    /// Something can be waited for: a track that plays or was paused.
    var hasTrack: Bool { guard let s = sound else { return false }; if case .failed = s.phase { return false }; return s.phase != .ended }
    /// Puts tracks behind the one that plays, in the order of their playlist, or takes them back out.
    func queue(_ ids: Set<UUID>) { upNext += library.all.lazy.flatMap(\.items).filter { ids.contains($0.id) && $0.kind == .audio && !self.upNext.contains($0.id) }.map(\.id) }
    func unqueue(_ ids: Set<UUID>) { upNext.removeAll(where: ids.contains) }
    private func playQueued() -> Bool {
        guard let i = upNext.lazy.compactMap({ self.library.item($0) }).first(where: { !self.catalog.isMissing($0) }) else { if !upNext.isEmpty { upNext = [] }; return false }
        // The old track leaves first, or it would begin its loop again while it fades away.
        let rest = upNext.drop { $0 != i.id }.dropFirst(); play(i); upNext = Array(rest)
        return true
    }
    /// A track that something waits for ends once, even one that would go round and round.
    private func followQueue() { sound?.follows = dj.current != nil || !upNext.isEmpty ? .next : nil }

    // MARK: Clock
    private var waiting: [MediaPlayback] { [dj.held?.playback].compactMap { $0 } + before.values.compactMap(\.playback) }
    private var audible: [MediaPlayback] { [picture, sound, announced].compactMap { $0 } + waiting + leaving }
    private func frame(_ host: Double) { for p in audible { p.pull(host) }; for p in previews.values { p.pull(host) } }
    private func tick(_ now: Double) {
        audible.forEach { $0.tick(now) }; previews.values.forEach { $0.tick(now) }
        if now - lastPublish > 0.1 { publish() }
        if audible.isEmpty, previews.isEmpty { clock.run(false) }
    }
    private func publish(force: Bool = false) {
        lastPublish = hostNow()
        for (lane, p) in [(video, picture), (audio, sound), (announcements, announced)] {
            func set<T: Equatable>(_ k: ReferenceWritableKeyPath<TransportLane, T>, _ v: T) { if lane[keyPath: k] != v { lane[keyPath: k] = v } }
            set(\.item, p?.item); set(\.duration, p?.isStill == true ? nil : p?.duration); set(\.phase, p?.phase ?? .paused)
            set(\.back, p.flatMap { $0.item.leavesAtEnd && $0.item.playback != .next ? before[lane.layer]?.media.item.name : nil })
            set(\.position, p?.position ?? 0); set(\.end, p.map { $0.duration == nil ? 0 : $0.outPoint } ?? 0)
        }
        // Outputs redraw whenever LiveState changes, so tell it only when the shown second changes.
        func whole(_ v: Double?) -> Double? { v.map { $0.rounded(.up) } }
        // A looping background has no end worth counting down to.
        let v = picture.flatMap { p in p.item.playback == .loop && !p.item.isForeground && p.item.settings.loopCount == nil ? nil : p.phase == .ended ? 0 : p.remaining }
        let a = sound.flatMap { $0.phase == .ended ? 0 : $0.remaining }
        let live = context.live, left = web.item == nil ? v : web.remaining
        if live.videoRemaining != whole(left) { live.videoRemaining = whole(left) }
        if live.audioRemaining != whole(a) { live.audioRemaining = whole(a) }
    }

    /// The page on air has a new time or name.
    func webChanged() { publish() }

    // MARK: Sound settings
    /// The chosen device while it is connected, otherwise the system's.
    private var outputDevice: String? { settings.value.outputDevice.flatMap { d in outputs.outputs.contains { $0.id == d } ? d : nil } }
    private func applySettings(_ s: MediaSettings) {
        for p in [picture, sound, announced].compactMap({ $0 }) + waiting where p.master != s.masterVolume { p.master = s.masterVolume }
        if let id = liveInput { sessions[id]?.setLevel(s.masterVolume) }
        DispatchQueue.main.async { [weak self] in self?.applyDevice() }
        if context.live.mediaTransition != s.transition { DispatchQueue.main.async { [weak self] in if let self, self.context.live.mediaTransition != self.settings.value.transition { self.context.live.mediaTransition = self.settings.value.transition } } }
    }
    private func applyDevice() {
        let d = outputDevice
        for p in audible where p.device != d { p.device = d }
        for s in sessions.values where s.device != d { s.device = d }
    }
    private func deviceListChanged() {
        if let d = settings.value.outputDevice, !outputs.outputs.contains(where: { $0.id == d }), audible.contains(where: { $0.device == d }) { post("The chosen audio device was disconnected. Sound now goes to \(outputs.defaultName).") }
        applyDevice()
    }

    // MARK: Files
    func locate(_ id: UUID) {
        guard let i = library.item(id) else { return }
        if let u = MediaItem.choose([i.kind], prompt: "Use this file", message: "Choose the file for “\(i.name)”.").first { library.relink(id, to: u) }
    }
    func locateAll() {
        let p = NSOpenPanel(); p.canChooseDirectories = true; p.canChooseFiles = false; p.message = "Choose a folder to search for missing files. Folders inside it are searched too."; p.prompt = "Search"
        guard p.runModal() == .OK, let u = p.url else { return }
        Task { let before = library.missing().count, n = await library.relinkMissing(in: u); post(n == before ? "All \(n) missing files were found." : "Found \(n) of \(before) missing files.", error: n == 0) }
    }
    func inspect(_ id: UUID) { inspected = id; context.ui.openWindow("media-inspector") }
    /// Takes items out of the bins and says so. The files stay, and the message or ⌘Z brings the items back.
    func remove(_ ids: Set<UUID>) {
        let gone = library.all.flatMap(\.items).filter { ids.contains($0.id) }; guard let first = gone.first else { return }
        library.remove(ids)
        let word = gone.allSatisfy { $0.kind == .audio } ? "tracks" : "items"
        context.postUndoable(first.kind == .input && gone.count == 1 ? "Removed “\(first.name)”." : gone.count == 1 ? "Removed “\(first.name)”. The file stays on disk." : "Removed \(gone.count) \(word). The files stay on disk.")
    }
    func remove(playlist p: MediaPlaylist) { library.removePlaylist(p.id); context.postUndoable("Deleted “\(p.name)”. The files stay on disk.") }
    func add(_ urls: [URL], to playlist: UUID?, before other: UUID? = nil) {
        guard !urls.isEmpty else { return }
        Task {
            let r = await library.add(urls, to: playlist, before: other)
            var t: [String] = []
            if !r.failed.isEmpty { t.append("Could not copy \(r.failed.prefix(3).joined(separator: ", "))\(r.failed.count > 3 ? " and \(r.failed.count - 3) more" : "").") }
            if !r.skipped.isEmpty { t.append("Not a picture, video or sound: \(r.skipped.prefix(3).joined(separator: ", "))\(r.skipped.count > 3 ? " and \(r.skipped.count - 3) more" : "").") }
            if r.elsewhere > 0 { t.append("\(r.elsewhere) \(r.elsewhere == 1 ? "file" : "files") went to the other bin, where that kind belongs.") }
            if !t.isEmpty { post(t.joined(separator: " "), error: !r.failed.isEmpty || r.added.isEmpty) }
        }
    }
    /// Quitting must not cut a recording short.
    func finish() {
        guard recorder.phase != .idle else { return }
        Task { await recorder.stop() }
        let limit = Date(timeIntervalSinceNow: 5)
        while recorder.phase != .idle, Date() < limit { RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.05)) }
    }
}
