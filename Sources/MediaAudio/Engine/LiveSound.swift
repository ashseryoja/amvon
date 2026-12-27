import Foundation
import Core

/// Hands on everything Amvon plays while it plays, for signals that carry sound. Players deliver theirs a tenth of a second ahead, so it leaves together with the picture.
final class LiveSound: SoundSource, @unchecked Sendable {
    /// Cameras and microphones arrive a moment late. A twenty-fifth of a second lets them in and nobody sees lips move early.
    static let margin = 0.04, step = 0.02
    private let bus: AudioBus, lock = NSLock()
    private var listeners: [UUID: @Sendable ([Float]) -> Void] = [:], timer: DispatchSourceTimer?
    init(_ b: AudioBus) { bus = b }

    func listen(_ receive: @escaping @Sendable ([Float]) -> Void) -> AnyObject {
        let id = UUID()
        lock.withLock {
            listeners[id] = receive
            guard timer == nil else { return }
            bus.begin(at: hostNow() - Self.margin)
            let t = DispatchSource.makeTimerSource(flags: .strict, queue: DispatchQueue(label: "amvon.audio.live", qos: .userInteractive))
            t.schedule(deadline: .now() + Self.step, repeating: Self.step, leeway: .milliseconds(1)); t.setEventHandler { [weak self] in self?.pass() }
            timer = t; t.resume()
        }
        return Listener { [weak self] in self?.leave(id) }
    }
    private func leave(_ id: UUID) { lock.withLock { listeners[id] = nil; if listeners.isEmpty { timer?.cancel(); timer = nil; bus.end() } } }
    private func pass() {
        guard let end = bus.index(at: hostNow() - Self.margin) else { return }
        let s = bus.read(upTo: end).samples, all = lock.withLock { Array(listeners.values) }
        if !s.isEmpty { all.forEach { $0(s) } }
    }
    private final class Listener { let end: () -> Void; init(_ e: @escaping () -> Void) { end = e }; deinit { end() } }
}
