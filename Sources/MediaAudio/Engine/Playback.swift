import AVFoundation
import Core

/// Host time in seconds, the clock shared by display, audio and players.
func hostNow() -> Double { CACurrentMediaTime() }
extension CMTime { init(_ s: Double) { self.init(seconds: s, preferredTimescale: 1_000_000) } }

/// One player with its frame output and audio tap. A playing item uses one; while looping a second one waits at the start.
@MainActor final class Voice {
    let player = AVPlayer(), item: AVPlayerItem, tap: PlayerTap?
    private let output: AVPlayerItemVideoOutput?
    private(set) var frame: CVPixelBuffer?
    private(set) var isPrimed = false
    /// When and where it was told to start; nil while it waits.
    private(set) var start: (media: Double, host: Double)?
    private var serial = 0, stopped = false, watch: NSKeyValueObservation?, release: (() -> Void)?

    init(_ f: MediaFile, bus: AudioBus?) {
        item = AVPlayerItem(asset: f.asset)
        if let v = f.video {
            var a: [String: Any] = [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA, kCVPixelBufferIOSurfacePropertiesKey as String: [:] as [String: Any], kCVPixelBufferMetalCompatibilityKey as String: true]
            if max(v.size.width, v.size.height) > 3840 { let k = 3840 / max(v.size.width, v.size.height); a[kCVPixelBufferWidthKey as String] = Int(v.size.width * k / 2) * 2; a[kCVPixelBufferHeightKey as String] = Int(v.size.height * k / 2) * 2 }
            if v.isHDR {
                a[AVVideoColorPropertiesKey] = [AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2, AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2, AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2]
                output = AVPlayerItemVideoOutput(outputSettings: a)
            } else { output = AVPlayerItemVideoOutput(pixelBufferAttributes: a) }
        } else { output = nil }
        tap = f.audio != nil ? bus.map(PlayerTap.init) : nil
        if let output { item.add(output) }
        if let t = f.audio, let tap { item.audioMix = tap.mix(for: t) }
        player.automaticallyWaitsToMinimizeStalling = false
        player.actionAtItemEnd = .pause
        player.allowsExternalPlayback = false
        player.replaceCurrentItem(with: item)
        tap?.attach(clock: item.timebase)
    }
    /// Throws when the file turns out to be unplayable.
    func ready() async throws {
        let status = await withCheckedContinuation { (c: CheckedContinuation<AVPlayerItem.Status, Never>) in
            var waiting = true
            // An async sequence of the status can lose a change that arrives between two requests; an observer cannot.
            watch = item.observe(\.status, options: [.initial, .new]) { [weak self] i, _ in
                DispatchQueue.main.async { MainActor.assumeIsolated {
                    let s = self?.stopped == false ? i.status : .failed
                    guard waiting, s != .unknown else { return }
                    waiting = false; self?.watch = nil; self?.release = nil; c.resume(returning: s)
                } }
            }
            release = { if waiting { waiting = false; c.resume(returning: .failed) } }
        }
        if status == .failed { throw item.error ?? PlaybackError.damaged }
    }
    func prime(at t: Double) async {
        serial += 1; let mine = serial
        isPrimed = false; start = nil; tap?.stopped()
        player.rate = 0
        guard await player.seek(to: CMTime(t), toleranceBefore: .zero, toleranceAfter: .zero), mine == serial, item.status == .readyToPlay else { return }
        _ = await player.preroll(atRate: 1)
        if mine == serial { isPrimed = true }
    }
    func run(from media: Double, at host: Double) {
        serial += 1; isPrimed = false
        guard item.status == .readyToPlay else { return }
        start = (media, host)
        player.setRate(1, time: CMTime(media), atHostTime: CMTime(host))
        tap?.started(media: media, host: host)
    }
    func pause() { serial += 1; player.cancelPendingPrerolls(); player.rate = 0; start = nil; tap?.stopped() }
    func stop() { stopped = true; watch = nil; release?(); release = nil; pause(); frame = nil; if let output { item.remove(output) }; item.audioMix = nil; player.replaceCurrentItem(with: nil) }
    var time: Double { let t = item.currentTime().seconds; return t.isFinite ? t : 0 }
    /// Host time at which the player reaches `media`.
    func host(when media: Double) -> Double? {
        guard let s = start else { return nil }
        if let tb = item.timebase, CMTimebaseGetRate(tb) != 0, hostNow() > s.host + 0.1 {
            let h = CMSyncConvertTime(CMTime(media), from: tb, to: CMClockGetHostTimeClock()).seconds
            if h.isFinite { return h }
        }
        return s.host + media - s.media
    }
    /// Fetches the frame due at `host`; false when it is the one already shown.
    func fetch(_ host: Double) -> Bool {
        guard let output else { return false }
        let t = output.itemTime(forHostTime: host)
        guard t.isNumeric, output.hasNewPixelBuffer(forItemTime: t), let b = output.copyPixelBuffer(forItemTime: t, itemTimeForDisplay: nil) else { return false }
        frame = b
        return true
    }
    func setVolume(_ v: Double, silent: Bool) { player.volume = Float(v); player.isMuted = silent; tap?.setGain(v) }
}

enum PlaybackError: LocalizedError {
    case missing, damaged
    var errorDescription: String? { switch self { case .missing: "The file is missing."; case .damaged: "The file is damaged or in a format macOS cannot play." } }
}

/// What a file contains, read once before playing.
struct MediaFile {
    struct Video { var size: CGSize; var orientation: CGImagePropertyOrientation; var isHDR: Bool }
    let asset: AVURLAsset; var duration: Double; var video: Video?; var audio: AVAssetTrack?
    static func open(_ url: URL, wantsVideo: Bool) async throws -> MediaFile {
        let asset = AVURLAsset(url: url, options: [AVURLAssetPreferPreciseDurationAndTimingKey: !wantsVideo])
        let (playable, duration) = try await asset.load(.isPlayable, .duration)
        guard playable, duration.seconds.isFinite, duration.seconds > 0 else { throw PlaybackError.damaged }
        let audio = try await asset.loadTracks(withMediaType: .audio).first
        var video: Video?
        if wantsVideo, let t = try await asset.loadTracks(withMediaType: .video).first {
            let (size, m, traits) = try await t.load(.naturalSize, .preferredTransform, .mediaCharacteristics)
            // Player outputs deliver frames as stored; turned recordings are turned back when drawing.
            let o: CGImagePropertyOrientation = m.b > 0.5 && m.c < -0.5 ? .right : m.b < -0.5 && m.c > 0.5 ? .left : m.a < -0.5 && m.d < -0.5 ? .down : .up
            video = Video(size: size, orientation: o, isHDR: traits.contains(.containsHDRVideo))
        }
        guard video != nil || audio != nil else { throw PlaybackError.damaged }
        return MediaFile(asset: asset, duration: duration.seconds, video: video, audio: audio)
    }
}

/// Plays one item: loading, in and out points, loops, fades and markers. All outputs share its feed.
@MainActor final class MediaPlayback {
    /// Belongs to the layer of the announcements.
    var isAnnounced = false
    enum Phase: Equatable { case loading, playing, paused, ended, failed(String) }
    let stamp: UUID, feed: SurfaceFeed
    private(set) var item: MediaItem
    private(set) var phase = Phase.loading { didSet { if phase != oldValue { onChange() } } }
    private(set) var file: MediaFile?
    var onChange: () -> Void = {}
    /// The end was reached, or for `next` is near enough to start the following item. True means something else took over.
    var onEnd: (_ early: Bool) -> Bool = { _ in false }
    var onMarker: (MediaMarker) -> Void = { _ in }
    /// Seconds before the end at which `next` may already start the following item.
    var lead: () -> Double = { 0 }
    var master = 1.0 { didSet { applyGain() } }
    // Rules of a DJ playlist, which come before the item's own: volume, seconds to play at most, and what follows.
    var level = 1.0 { didSet { if level != oldValue { applyGain() } } }
    var longest: Double? { didSet { if longest != oldValue { offeredNext = false; if let v = voice { limit(v) } } } }
    var follows: PlaybackMode? { didSet { if follows != oldValue { modeChanged() } } }
    private var mode: PlaybackMode { follows ?? item.playback }
    var device: String? { didSet { for v in [voice, spare] { v?.player.audioOutputDeviceUniqueID = device } } }

    private let bus: AudioBus?, silent: Bool
    private var voice: Voice?, spare: Voice?
    private var wantsPlay: Bool, stopped = false
    private var plays = 0, offeredNext = false
    private var lastPosition = 0.0, seekTarget: Double?, seeking = false, startedAt = 0.0, stillEnds: Double?, stillLeft: Double?
    private var fade: (from: Double, to: Double, begin: Double, length: Double, done: () -> Void)?
    private(set) var fadeLevel = 1.0

    init(_ m: LiveMedia, bus: AudioBus?, silent: Bool, autoplay: Bool = true) {
        stamp = m.stamp; item = m.item; self.bus = bus; self.silent = silent; wantsPlay = autoplay
        feed = SurfaceFeed(m.item)
    }
    var isStill: Bool { item.kind == .image }
    var isPlaying: Bool { phase == .playing || (phase == .loading && wantsPlay) }
    var duration: Double? { file?.duration }
    var inPoint: Double { min(max(0, item.inPoint), max(0, (duration ?? .infinity) - 0.1)) }
    var outPoint: Double { let d = duration ?? .infinity, o = item.outPoint ?? d, end = o > inPoint + 0.05 ? min(o, d) : d; return longest.map { min(end, inPoint + max(0.1, $0)) } ?? end }
    /// It stops while the music still goes on, so its end needs a fade.
    var isCut: Bool { duration.map { outPoint < $0 - 0.05 } ?? false }
    /// While loading, the player still stands at the start of the file, so the place it will start from counts.
    var position: Double { seekTarget ?? (phase == .loading ? nil : voice).map { min(max($0.time, 0), outPoint) } ?? inPoint }
    var remaining: Double? { duration == nil ? nil : max(0, outPoint - position) }
    /// The dissolve may not take more than half of the part that loops.
    private var overlap: Double { min(max(0, item.settings.softLoop), (outPoint - inPoint) / 2) }

    // MARK: Loading
    func load(_ url: URL?, stillNow: Bool = false) {
        guard let url, FileManager.default.fileExists(atPath: url.path) else { phase = .failed(PlaybackError.missing.localizedDescription); return }
        if isStill {
            func show(_ i: CGImage?) {
                guard !stopped else { return }
                guard let i else { phase = .failed(PlaybackError.damaged.localizedDescription); return }
                feed.push(.still(i)); phase = wantsPlay ? .playing : .paused; armStill()
            }
            if stillNow { show(StillImages.load(url)) } else { Task { let i = await Task.detached(priority: .userInitiated) { StillImages.load(url) }.value; show(i) } }
            return
        }
        Task {
            do {
                let f = try await MediaFile.open(url, wantsVideo: item.kind == .video)
                guard !stopped else { return }
                file = f
                if let v = f.video { feed.orientation = v.orientation; feed.displaySize = v.size }
                let v = Voice(f, bus: bus)
                v.player.audioOutputDeviceUniqueID = device
                voice = v; applyGain()
                try await v.ready()
                guard !stopped else { return }
                let from = seekTarget ?? inPoint
                limit(v)
                await v.prime(at: from)
                guard !stopped, phase == .loading else { return }
                seekTarget = nil; lastPosition = from - 0.001
                if wantsPlay { startVoice(from: from) } else { phase = .paused }
                prepareSpare()
            } catch { if !stopped { phase = .failed((error as? PlaybackError)?.localizedDescription ?? PlaybackError.damaged.localizedDescription) } }
        }
    }
    private func limit(_ v: Voice) { v.item.forwardPlaybackEndTime = outPoint < (duration ?? 0) - 0.01 ? CMTime(outPoint) : .invalid }
    private func startVoice(from t: Double) { startedAt = hostNow(); voice?.run(from: t, at: startedAt + 0.03); phase = .playing }
    private var willLoop: Bool { mode == .loop && !(item.settings.loopCount.map { plays + 1 >= $0 } ?? false) }
    private func prepareSpare() {
        guard let f = file, !isStill, !stopped, mode == .loop else { spare?.stop(); spare = nil; return }
        if spare == nil { spare = Voice(f, bus: bus); spare?.player.audioOutputDeviceUniqueID = device; applyGain() }
        guard let s = spare else { return }
        limit(s)
        Task { try? await s.ready(); if s === spare, s.start == nil { await s.prime(at: inPoint) } }
    }

    // MARK: Transport
    func play() {
        wantsPlay = true
        switch phase {
        case .paused:
            if isStill { phase = .playing; if let l = stillLeft { stillEnds = hostNow() + l } } else { let p = position; seekTarget = nil; startVoice(from: p >= outPoint - 0.05 ? inPoint : p) }
        case .ended: plays = 0; offeredNext = false; lastPosition = inPoint - 0.001; if isStill { phase = .playing; armStill() } else { startVoice(from: inPoint); prepareSpare() }
        default: break
        }
    }
    func pause() {
        wantsPlay = false
        guard phase == .playing else { return }
        if isStill { stillLeft = stillEnds.map { max(0.1, $0 - hostNow()) }; stillEnds = nil; phase = .paused; return }
        if let s = spare, let b = s.start { if hostNow() >= b.host { swap() } else { s.pause(); prepareSpare() } }
        voice?.pause(); phase = .paused
    }
    func seek(_ t: Double) {
        let t = min(max(t, 0), max(0, (duration ?? t) - 0.02))
        guard !isStill else { return }
        seekTarget = t; offeredNext = false; lastPosition = t
        guard phase != .loading else { return }
        if let s = spare, s.start != nil { s.pause(); prepareSpare() }
        if phase == .ended { phase = .paused }
        // While dragging, only the newest position matters.
        guard !seeking else { return }
        seeking = true
        Task {
            while let next = seekTarget, !stopped, let v = voice {
                v.tap?.stopped()
                if phase == .playing { v.pause() }
                _ = await v.player.seek(to: CMTime(next), toleranceBefore: .zero, toleranceAfter: .zero)
                if seekTarget == next { lastPosition = next - 0.001; seekTarget = nil; if phase == .playing { startVoice(from: next) } }
            }
            seeking = false
        }
    }
    func stop() { stopped = true; fade = nil; voice?.stop(); spare?.stop(); voice = nil; spare = nil }
    func update(_ i: MediaItem) {
        let old = item
        item = i; feed.update(i); applyGain()
        guard old.inPoint != i.inPoint || old.outPoint != i.outPoint || old.playback != i.playback || old.settings.softLoop != i.settings.softLoop || old.settings.loopCount != i.settings.loopCount || old.settings.stillDuration != i.settings.stillDuration else { return }
        modeChanged()
    }
    /// What comes at the end is different now: a loop that was getting ready is called off, or gets ready.
    private func modeChanged() {
        offeredNext = false
        if isStill { armStill(); return }
        if let v = voice { limit(v) }
        if phase == .playing, let s = spare, let b = s.start, hostNow() >= b.host { swap() } else { spare?.pause(); prepareSpare() }
    }

    // MARK: Volume
    func fade(from: Double? = nil, to: Double, over length: Double, then done: @escaping () -> Void = {}) {
        if let from { fadeLevel = from }
        guard length > 0.01 else { fade = nil; fadeLevel = to; applyGain(); done(); return }
        fade = (fadeLevel, to, hostNow(), length, done); applyGain()
    }
    private func applyGain() {
        let g = item.volume * master * level * fadeLevel
        var a = 1.0, b = 0.0
        if let s = spare?.start { let t = overlap > 0 ? min(1, max(0, (hostNow() - s.host) / overlap)) : (hostNow() >= s.host ? 1 : 0); a = cos(t * .pi / 2); b = overlap > 0 ? sin(t * .pi / 2) : 1 }
        voice?.setVolume(g * a, silent: silent); spare?.setVolume(g * b, silent: silent)
    }

    // MARK: Clock
    /// Called about 50 times a second.
    func tick(_ now: Double) {
        if let f = fade {
            let t = min(1, (now - f.begin) / f.length)
            fadeLevel = f.from + (f.to - f.from) * t; applyGain()
            if t >= 1 { fade = nil; f.done() }
        }
        guard phase == .playing, !stopped else { return }
        if isStill { if let e = stillEnds, now >= e { stillEnds = nil; if !onEnd(false) { phase = .ended } }; return }
        guard let v = voice, seekTarget == nil else { return }
        advance(now)
        guard phase == .playing, let v = voice === v ? v : voice else { return }
        let p = position
        if p > lastPosition { cross(lastPosition, p); lastPosition = p }
        if phase != .playing || voice !== v { return }
        let end = outPoint
        if willLoop {
            if let s = spare, s.start == nil, s.isPrimed, let out = v.host(when: end), out - overlap - now < 0.5 {
                s.run(from: inPoint, at: max(out - overlap, now + 0.02)); applyGain()
            }
        } else {
            if mode == .next, !offeredNext, end - p <= min(lead(), (end - inPoint) / 2) { offeredNext = true; if onEnd(true) { return } }
            if p >= end - 0.02 || (v.player.rate == 0 && now - startedAt > 0.5 && p >= end - 0.15) { v.pause(); phase = .ended; _ = onEnd(false); return }
        }
        // A slow disk may stall the player; pick up again from the same place.
        if v.player.rate == 0, now - startedAt > 0.7, p < end - 0.15 { startVoice(from: p) }
        if spare?.start != nil, overlap > 0 { applyGain() }
    }
    private func advance(_ now: Double) { if let s = spare?.start, now >= s.host + overlap { swap() } }
    private func swap() {
        guard let s = spare else { return }
        if lastPosition < outPoint { cross(lastPosition, outPoint + 0.001) }
        spare = voice; voice = s; plays += 1; lastPosition = inPoint - 0.001
        spare?.pause(); prepareSpare(); applyGain()
    }
    private func cross(_ a: Double, _ b: Double) {
        guard b - a < 1 else { return }
        for m in item.settings.markers.sorted(by: { $0.time < $1.time }) where m.time > a && m.time <= b { onMarker(m) }
    }
    private func armStill() { stillLeft = mode == .next ? max(0.5, item.settings.stillDuration ?? 10) : nil; stillEnds = phase == .playing ? stillLeft.map { hostNow() + $0 } : nil }
    /// Called for every screen refresh.
    func pull(_ host: Double) {
        // While loading, the player still stands at the start of the file and not at the in point.
        guard file?.video != nil, let v = voice, !stopped, phase != .loading else { return }
        if phase == .playing { advance(host) }
        if let s = spare, let b = s.start, host >= b.host, overlap > 0, voice === v {
            _ = v.fetch(host); _ = s.fetch(host)
            if let x = v.frame, let y = s.frame { feed.push(.blend(x, y, min(1, (host - b.host) / overlap))) }
        } else if let v = voice, v.fetch(host), let f = v.frame { feed.push(.buffer(f)) }
    }
}
