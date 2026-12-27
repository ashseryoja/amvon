import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import Screens

@MainActor @Suite(.serialized) struct TransitionPictures {
    let whole = ProRect(0, 0, 1920, 1080)
    func bench(_ kind: Core.Transition.Kind, _ from: ProColor = red, _ to: ProColor = green) throws -> Bench {
        let b = try Bench(); b.put(makeSlide([], background: from)); b.put(makeSlide([], background: to), Core.Transition(kind, duration: 10)); return b
    }
    @Test func cutIsImmediate() throws { let p = try bench(.cut).pixels(); #expect(p.at(960, 540).g > 0.95); #expect(p.at(960, 540).r < 0.05) }
    @Test func dissolveBetweenSolidSlidesNeverDips() throws {
        let b = try bench(.dissolve)
        #expect(try b.pixels().at(960, 540).r > 0.95)
        let half = try b.pixels(after: 5).at(960, 540)
        #expect(near(half.r, 0.5)); #expect(near(half.g, 0.5)); #expect(near(half.r + half.g, 1))
        #expect(try b.pixels(after: 9.99).at(960, 540).g > 0.95)
    }
    @Test func dissolveFromSolidToTransparentShowsWhatIsBelow() throws {
        let b = try Bench(); b.put(makeSlide([], background: red)); b.put(makeSlide([colorBox(ProRect(0, 0, 960, 1080), green)]), Core.Transition(.dissolve, duration: 10))
        let p = try b.pixels(after: 5)
        #expect(near(p.at(400, 540).r, 0.5)); #expect(near(p.at(400, 540).g, 0.5)); #expect(near(p.at(1500, 540).r, 0.5)); #expect(p.at(1500, 540).g < 0.05)
    }
    @Test func fadeThroughBlackIsBlackHalfway() throws {
        let b = try bench(.fadeThroughBlack), p = try b.pixels(after: 5).at(960, 540)
        #expect(max(p.r, p.g) < 0.06); #expect(try b.pixels(after: 1).at(960, 540).r > 0.6); #expect(try b.pixels(after: 9).at(960, 540).g > 0.6)
    }
    @Test func wipeMovesAnEdgeAcross() throws {
        let b = try bench(.wipe), p = try b.pixels(after: 5)
        #expect(p.at(200, 540).g > 0.95); #expect(p.at(1700, 540).r > 0.95); #expect(p.at(1700, 540).g < 0.05); #expect(p.at(200, 540).r < 0.05)
        // Without a gap between the two pictures anywhere along the way.
        for x in stride(from: 10.0, to: 1920, by: 90) { let c = p.at(x, 540); #expect(c.r + c.g > 0.72) }
        #expect(try b.pixels(after: 9.99).at(1900, 540).g > 0.9)
    }
    @Test func pushesMoveBothPictures() throws {
        for (kind, new, old) in [(Core.Transition.Kind.slideLeft, (1800.0, 540.0), (100.0, 540.0)), (.slideRight, (100, 540), (1800, 540)), (.slideUp, (960, 1000), (960, 60)), (.slideDown, (960, 60), (960, 1000))] {
            let p = try bench(kind).pixels(after: 5)
            #expect(p.at(new.0, new.1).g > 0.95, "\(kind)"); #expect(p.at(old.0, old.1).r > 0.95, "\(kind)")
        }
    }
    @Test func zoomGrowsFromTheCentre() throws {
        let p = try bench(.zoom, .black, green).pixels(after: 3)
        #expect(p.at(960, 540).g > 0.1); #expect(p.at(20, 540).g < 0.02); #expect(p.at(1900, 540).g < 0.02); #expect(p.at(960, 10).g < 0.02); #expect(p.at(960, 1070).g < 0.02)
    }
    @Test func interruptedTransitionsDoNotJump() throws {
        for kind in Core.Transition.Kind.allCases where kind != .cut {
            let b = try Bench(); b.put(makeSlide([], background: red))
            b.put(makeSlide([], background: green), Core.Transition(kind, duration: 0.6))
            Thread.sleep(forTimeInterval: 0.25)
            let before = try b.pixels()
            b.put(makeSlide([], background: blue), Core.Transition(kind, duration: 0.6))
            let after = try b.pixels()
            // A few hundredths of a second passed between the two pictures.
            for x in [100.0, 500, 960, 1400, 1800] { let p = before.at(x, 540), q = after.at(x, 540); if kind != .wipe, kind != .slideLeft, kind != .slideRight { #expect(near(p.r, q.r, 0.3), "\(kind) \(x)"); #expect(near(p.g, q.g, 0.3), "\(kind) \(x)") } }
            _ = try b.pixels(after: 0.5)
            #expect(try b.pixels(after: 1.5).at(960, 540).b > 0.95, "\(kind)")
        }
    }
    @Test func oldPicturesAreRemoved() async throws {
        let b = try Bench()
        for i in 0..<20 { b.put(makeSlide([], background: i % 2 == 0 ? red : green), Core.Transition(.dissolve, duration: 0.2)) }
        func count() -> Int { b.picture.root.sublayers!.reduce(0) { $0 + ($1.sublayers?.count ?? 0) } }
        #expect(count() <= 7)
        try await Task.sleep(for: .seconds(0.5))
        #expect(count() == 1)
        b.live.clear(.slide); b.picture.refresh(animated: true); #expect(count() == 1)
        try await Task.sleep(for: .seconds(0.5)); #expect(count() == 0)
    }
    @Test func slideTransitionWinsOverTheGlobalOne() throws {
        let b = try Bench(); b.put(makeSlide([], background: red))
        var s = makeSlide([], background: green); s.transition = Core.Transition(.slideLeft, duration: 10)
        b.put(s, Core.Transition(.cut))
        let p = try b.pixels(after: 5); #expect(p.at(100, 540).r > 0.95); #expect(p.at(1800, 540).g > 0.95)
        var c = makeSlide([], background: blue); c.transition = Core.Transition(.cut, duration: 0)
        b.put(c, Core.Transition(.dissolve, duration: 10)); #expect(try b.pixels().at(960, 540).b > 0.95)
        // Switched off in the file: the global transition counts.
        var off = makeSlide([], background: red); off.transition = Core.Transition(.dissolve, duration: 9); off.raw.edit([5, 3]) { $0.set(2, bool: false) }
        #expect(Core.Transition.own(off) == nil)
    }
}
