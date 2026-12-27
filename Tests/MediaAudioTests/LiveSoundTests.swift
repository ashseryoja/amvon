import AVFoundation
import Testing
import Core
@testable import MediaAudio

@Suite(.serialized) @MainActor struct LiveSoundTests {
    private final class Heard: @unchecked Sendable { private let lock = NSLock(); private var s: [Float] = []
        func add(_ x: [Float]) { lock.withLock { s += x } }
        var all: [Float] { lock.withLock { s } } }
    @Test func listenersHearWhatPlaysWhileItPlays() async throws {
        let b = Bench(), w = b.file("tone.wav"); try Make.tone(w, seconds: 6, hertz: 440, level: 0.4)
        let source = try #require(b.context.sound), one = Heard(), two = Heard()
        var a: AnyObject? = source.listen { one.add($0) }, c: AnyObject? = source.listen { two.add($0) }
        // The recorder's own line stays untouched by the listeners, and the other way round.
        #expect(!b.engine.bus.isActive && b.engine.bus.isWanted)
        let began = hostNow(); b.engine.play(b.item(w, .audio))
        #expect(await soon { one.all.contains { abs($0) > 0.01 } }, "the tone arrives"); await pause(1.2)
        let s = one.all, left = stride(from: 0, to: s.count, by: 2).map { s[$0] }, passed = hostNow() - began
        #expect(abs(Double(s.count) / 96_000 - passed) < 0.3 && !two.all.isEmpty, "as much sound as time")
        let start = try #require(left.firstIndex { abs($0) > 0.01 }), tone = left[(start + 9600)...]; #expect(tone.count > 24_000 && abs((tone.map(abs).max() ?? 0) - 0.4) < 0.05)
        let silent = stride(from: tone.startIndex, to: tone.endIndex - 480, by: 480).filter { i in tone[i..<i + 480].allSatisfy { abs($0) < 0.05 } }; #expect(silent.isEmpty, "no holes")
        a = nil; c = nil; _ = (a, c); await pause(0.1); #expect(!b.engine.bus.isWanted, "without a listener nothing is collected")
    }
}
