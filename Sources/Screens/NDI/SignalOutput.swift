import AppKit
import Metal
import Core
import Render

/// What the setup window tells about each signal.
@MainActor final class SignalStates: ObservableObject {
    struct Info: Equatable { var state = SignalSender.State.starting, name: String?
        var receivers: Int { if case .sending(let n) = state { n } else { 0 } } }
    @Published private(set) var all: [OutputPlan.Key: Info] = [:]
    func set(_ i: Info?, for k: OutputPlan.Key) { if all[k] != i { all[k] = i } }
}

/// An output without a window: the picture of its screen goes out as an NDI signal.
@MainActor final class SignalOutput: OutputPresenting {
    private(set) var item: OutputPlan.Item
    private let surface: OutputSurface, states: SignalStates
    private weak var sound: SoundSource?
    private var frames: FrameRenderer?, converter: SignalConverter?, size = CGSize.zero
    private(set) var sender: SignalSender?
    private var pattern: TestPattern?
    /// Pictures that were turned into frames. Stays where it is while nothing on the screen changes.
    private(set) var drawn = 0

    init(_ item: OutputPlan.Item, context: AppContext, states: SignalStates) {
        self.item = item; self.states = states; sound = context.sound
        surface = OutputSurface(context: context, item: item)
        rebuild(); connect()
        // What is on air already should be there from the first frame instead of fading in.
        surface.picture.refresh(animated: false)
    }
    /// Size in pixels: that of the screen, or of the part this output has of it. Colour is shared by two pixels, so the width is even.
    static func size(of i: OutputPlan.Item) -> CGSize {
        func whole(_ v: Double, _ step: Double) -> Double { min(max((v / step).rounded() * step, 16), 8192) }
        return CGSize(width: whole(i.size.width * i.region.width, 2), height: whole(i.size.height * i.region.height, 2))
    }
    private var signal: NDISignal { item.target.ndi ?? NDISignal() }
    private var name: String { if case .ndi(let n) = item.target.kind, !n.isEmpty { n } else { item.title } }

    private func rebuild() {
        let s = Self.size(of: item)
        guard s != size || frames == nil else { return }
        size = s
        // Slides are laid out for two pixels per point, so half the size gives one to one.
        surface.resize(to: CGSize(width: s.width / 2, height: s.height / 2), scale: 2)
        frames = FrameRenderer(surface.root, size: s, scale: 2)
        converter = frames.flatMap { SignalConverter($0.device) }
    }
    private func connect() {
        let s = signal
        if sender?.name != name || sender?.groups != s.groups {
            sender?.stop()
            let gate = Gate(), key = item.key, states = states
            let box = Weak(self)
            sender = SignalSender(name: name, groups: s.groups, sound: sound, wants: { t, isFirst in
                // A busy interface gets one request, not a queue of them.
                guard gate.enter(isFirst) else { return }
                DispatchQueue.main.async { MainActor.assumeIsolated { box.value?.draw(at: t, anyway: gate.leave()) } }
            }, changed: { [weak states] st in
                DispatchQueue.main.async { MainActor.assumeIsolated { guard let o = box.value, o.sender != nil, let states else { return }; states.set(.init(state: st, name: o.sender?.fullName), for: key) } }
            })
            states.set(.init(), for: key)
        }
        sender?.pace(s.rateN, s.rateD, delay: item.target.delayFrames, sound: s.sendsSound)
    }
    private func draw(at t: Double, anyway: Bool) {
        guard let frames, let converter, let sender else { return }
        guard let picture = frames.renderChanges(at: t, clears: item.target.isSeeThrough) ?? (anyway ? frames.texture : nil) else { return }
        drawn += 1
        converter.convert(picture, on: frames.queue, alpha: signal.alpha) { [weak sender] in sender?.offer($0) }
    }
    func update(_ new: OutputPlan.Item) {
        guard new != item else { return }
        let old = item; item = new
        surface.update(new); rebuild(); connect(); show(pattern)
        if old.target != new.target || old.size != new.size { sender?.refresh() }
    }
    func show(_ p: TestPattern?) { pattern = p; surface.show(p) }
    func close() { sender?.stop(); sender = nil; states.set(nil, for: item.key) }
    /// Before the program ends, so receivers hear at once that the signal is gone.
    func closeAndWait() { sender?.stop(waiting: true); close() }

    private struct Weak: @unchecked Sendable { weak var value: SignalOutput?; init(_ v: SignalOutput) { value = v } }
    private final class Gate: @unchecked Sendable {
        private let lock = NSLock(); private var isBusy = false, isFirst = false
        func enter(_ first: Bool) -> Bool { lock.withLock { isFirst = isFirst || first; defer { isBusy = true }; return !isBusy } }
        func leave() -> Bool { lock.withLock { defer { isBusy = false; isFirst = false }; return isFirst } }
    }
}
