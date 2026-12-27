import Foundation
import os
import QuartzCore
import NDIBridge
import Core

/// Sends the frames of one signal at an even pace on a thread of its own, so nothing the interface does can make the picture stutter.
/// Without a receiver it only stays visible in the network: no picture is drawn, turned into YUV or packed.
final class SignalSender: @unchecked Sendable {
    enum State: Equatable { case starting, sending(receivers: Int), failed }
    let name: String, groups: String
    /// The name others see, with the name of this Mac.
    private(set) var fullName: String?
    /// Asks for the frame of a moment. Called on the sender's thread; a slow answer costs a repeated frame, not the pace.
    /// The second value: there is no picture yet, so one is needed even when nothing changes.
    private let wants: @Sendable (Double, Bool) -> Void
    private let changed: @Sendable (State) -> Void
    private let lock = NSLock()
    private var isStopped = false, rate = (n: 60, d: 1), delay = 0, sendsSound = false
    private weak var sound: SoundSource?
    /// Sound that waits for its frame.
    private let voice = Voice()
    private var newest: SignalFrame?, isStale = true, state = State.starting
    private var sent = 0, late = 0
    private let finished = DispatchSemaphore(value: 0)

    init(name: String, groups: String, sound: SoundSource? = nil, wants: @escaping @Sendable (Double, Bool) -> Void, changed: @escaping @Sendable (State) -> Void) {
        self.name = name; self.groups = groups; self.wants = wants; self.changed = changed; self.sound = sound
        let t = Thread { [self] in run() }
        t.name = "amvon.ndi"; t.qualityOfService = .userInteractive; t.start()
    }
    func pace(_ n: Int, _ d: Int, delay k: Int, sound s: Bool = false) { lock.withLock { rate = (max(1, n), max(1, d)); delay = min(max(k, 0), 60); sendsSound = s } }
    /// The newest picture; sent again and again until the next one comes.
    func offer(_ f: SignalFrame) { lock.withLock { newest = f } }
    /// The next frame is drawn also when the screen stands still, because the signal itself changed.
    func refresh() { lock.withLock { isStale = true } }
    func stop(waiting: Bool = false) { lock.withLock { isStopped = true }; if waiting { _ = finished.wait(timeout: .now() + 1) } }
    /// Frames sent, and how many of them left more than half a frame late.
    var counts: (sent: Int, late: Int) { lock.withLock { (sent, late) } }

    private static let names = OSAllocatedUnfairLock(initialState: Set<String>())
    private static func take(_ n: String) -> Bool { names.withLock { $0.insert(n).inserted } }
    private func tell(_ s: State) { let new = lock.withLock { let n = s != state; state = s; return n }; if new { changed(s) } }
    private func run() {
        // One name can be sent only once: an output that was just switched off or changed first has to be gone.
        for _ in 0..<200 where !Self.take(name) { usleep(5000) }
        defer { Self.names.withLock { _ = $0.remove(name) }; finished.signal() }
        guard let ndi = NDILibrary.shared, let me = name.withCString({ n in groups.withCString { g -> UnsafeMutableRawPointer? in
            var s = NDISenderSettings(name: n, groups: groups.isEmpty ? nil : g, clocksVideo: false, clocksAudio: false); return ndi.create(&s) } }) else { tell(.failed); return }
        if let s = ndi.source(me)?.pointee.name { let n = String(cString: s); lock.withLock { fullName = n } }
        var line: [SignalFrame] = [], leaving: SignalFrame?, begin = 0.0, n = 0.0, pace = (n: 0, d: 0), checked = -1.0, receivers = 0, ear: AnyObject?
        tell(.sending(receivers: 0))
        while true {
            let (over, r, k, speaks) = lock.withLock { (isStopped, rate, delay, sendsSound) }
            if over { break }
            var now = CACurrentMediaTime()
            if receivers == 0 || now - checked > 0.25 {
                // With nobody there this waits until somebody comes.
                let before = receivers
                receivers = Int(ndi.connections(me, before == 0 ? 200 : 0)); checked = CACurrentMediaTime()
                if receivers != before { tell(.sending(receivers: receivers)) }
                if receivers == 0 { if before != 0 { ndi.video(me, nil); leaving = nil; line = []; ear = nil }; lock.withLock { newest = nil; isStale = true }; continue }
                if before == 0 { pace = (0, 0) }
                now = checked
            }
            let step = Double(r.d) / Double(r.n)
            if speaks != (ear != nil) { voice.empty(); ear = speaks ? lock.withLock { sound }?.listen { [voice] in voice.add($0) } : nil }
            if pace.n != r.n || pace.d != r.d || now - (begin + n * step) > 0.25 { pace = (r.n, r.d); begin = now; n = 0 }
            let due = begin + n * step
            wants(due + step, lock.withLock { defer { isStale = false }; return isStale })
            Self.sleep(until: due)
            if ear != nil, var s = voice.take(waiting: Double(k) * step) {
                s.withUnsafeMutableBytes { p in
                    var a = NDIAudioFrame()
                    a.sampleRate = 48000; a.channels = 2; a.samples = Int32(p.count / 8); a.timecode = NDITimecodeAutomatic; a.format = NDIFormatFloat; a.data = p.baseAddress?.assumingMemoryBound(to: UInt8.self); a.stride = Int32(p.count / 2)
                    ndi.audio(me, &a)
                }
            }
            if let f = lock.withLock({ newest }) { line.append(f) }
            while line.count > k + 1 { line.removeFirst() }
            if let f = line.first {
                var v = NDIVideoFrame()
                v.width = Int32(f.width); v.height = Int32(f.height); v.format = f.hasAlpha ? NDIFormatUYVA : NDIFormatUYVY; v.rateN = Int32(r.n); v.rateD = Int32(r.d); v.aspect = Float(f.width) / Float(f.height)
                v.scan = 1; v.timecode = NDITimecodeAutomatic; v.data = f.buffer.contents().assumingMemoryBound(to: UInt8.self); v.stride = Int32(f.stride)
                let isLate = CACurrentMediaTime() - due > step / 2
                // Returns at once; the library reads the picture until the next call.
                ndi.video(me, &v); leaving = f
                lock.withLock { sent += 1; if isLate { late += 1 } }
            }
            n += 1
        }
        ear = nil; ndi.video(me, nil); _ = leaving
        ndi.destroy(me)
    }
    /// Holds back as much sound as the picture is delayed.
    final class Voice: @unchecked Sendable {
        private let lock = NSLock()
        private var held: [Float] = []
        func empty() { lock.withLock { held = [] } }
        func add(_ s: [Float]) { lock.withLock { held += s; if held.count > 96_000 * 4 { held.removeFirst(held.count - 96_000 * 4) } } }
        /// Everything older than `seconds`, one channel after the other.
        func take(waiting seconds: Double) -> [Float]? {
            let s = lock.withLock { () -> [Float] in
                let n = held.count - Int(seconds * 48000) * 2
                guard n > 1 else { return [] }
                defer { held.removeFirst(n) }
                return Array(held.prefix(n))
            }
            guard !s.isEmpty else { return nil }
            let n = s.count / 2
            return [Float](unsafeUninitializedCapacity: n * 2) { p, c in for i in 0..<n { p[i] = s[i * 2]; p[n + i] = s[i * 2 + 1] }; c = n * 2 }
        }
    }
    private static let ticks: Double = { var i = mach_timebase_info_data_t(); mach_timebase_info(&i); return 1e9 * Double(i.denom) / Double(i.numer) }()
    private static func sleep(until t: Double) { if t > CACurrentMediaTime() { mach_wait_until(UInt64(t * ticks)) } }
}
