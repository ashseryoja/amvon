import AppKit

/// Two rhythms: the display for pictures, and a steady timer for fades, loops and markers that also runs while the display sleeps.
@MainActor final class FrameClock: NSObject {
    var onFrame: (Double) -> Void = { _ in }, onTick: (Double) -> Void = { _ in }
    private var link: CADisplayLink?, timer: DispatchSourceTimer?, watch: NSObjectProtocol?
    private(set) var isRunning = false

    func run(_ on: Bool) {
        guard on != isRunning else { return }
        isRunning = on
        if on {
            let t = DispatchSource.makeTimerSource(queue: .main)
            t.schedule(deadline: .now(), repeating: 0.02, leeway: .milliseconds(2))
            t.setEventHandler { [weak self] in MainActor.assumeIsolated { guard let self else { return }; let n = hostNow(); self.onTick(n); if self.link == nil { self.onFrame(n) } } }
            timer = t; t.resume(); connect()
            watch = NotificationCenter.default.addObserver(forName: NSApplication.didChangeScreenParametersNotification, object: nil, queue: .main) { [weak self] _ in MainActor.assumeIsolated { self?.connect() } }
        } else {
            timer?.cancel(); timer = nil; link?.invalidate(); link = nil
            if let w = watch { NotificationCenter.default.removeObserver(w); watch = nil }
        }
    }
    /// The fastest display sets the pace, so no output has to wait.
    private func connect() {
        link?.invalidate()
        link = NSScreen.screens.max { $0.maximumFramesPerSecond < $1.maximumFramesPerSecond }?.displayLink(target: self, selector: #selector(fire))
        link?.preferredFrameRateRange = CAFrameRateRange(minimum: 30, maximum: 60, preferred: 60)
        link?.add(to: .main, forMode: .common)
    }
    @objc private func fire(_ l: CADisplayLink) { onFrame(l.targetTimestamp) }
}
