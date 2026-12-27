import AppKit
import Metal
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import Screens

/// One output with everything that happens to its picture, drawn into an image.
@MainActor private func output(_ change: (inout OutputTarget) -> Void = { _ in }, region: CGRect = CGRect(x: 0, y: 0, width: 1, height: 1), blend: OutputPlan.Blend = .init(), size: CGSize = CGSize(width: 192, height: 108), slide: ProSlide) throws -> Pixels {
    let c = temporaryContext(), id = c.workspace.screens.items[0].id
    c.live.slideTransition = .init(.cut); c.live.slide = LiveSlide(document: nil, cueID: "x", slide: slide)
    var t = OutputTarget(); change(&t)
    let s = OutputSurface(context: c, item: .init(key: .init(screen: id, output: 0), place: .window, title: "A", isStage: false, region: region, size: ProSize(1920, 1080), blend: blend, target: t))
    s.resize(to: size, scale: 1); s.picture.refresh(animated: false)
    let f = try #require(FrameRenderer(s.root, size: size))
    return Pixels(try #require(f.image(at: CACurrentMediaTime())))
}
private let halves = makeSlide([colorBox(ProRect(0, 0, 960, 1080), red), colorBox(ProRect(960, 0, 960, 1080), green)])

@Suite(.serialized) @MainActor struct Outputs {
    @Test func cornerPinMovesEachCorner() {
        let size = CGSize(width: 1000, height: 500), o = [ProSize(0.1, 0.2), ProSize(-0.1, 0), ProSize(0, -0.1), ProSize(0.05, 0)], m = Geometry.cornerPin(o, size: size)
        // From the bottom left: top left, top right, bottom right, bottom left.
        for (from, to) in [(CGPoint(x: 0, y: 500), CGPoint(x: 100, y: 400)), (CGPoint(x: 1000, y: 500), CGPoint(x: 900, y: 500)), (CGPoint(x: 1000, y: 0), CGPoint(x: 1000, y: 50)), (.zero, CGPoint(x: 50, y: 0))] {
            let p = Geometry.apply(m, to: from); #expect(near(p.x, to.x, 1e-6) && near(p.y, to.y, 1e-6), "\(from) went to \(p)")
        }
        #expect(CATransform3DIsIdentity(Geometry.cornerPin(Array(repeating: ProSize(0, 0), count: 4), size: size)))
    }
    @Test func cornerPinReachesThePicture() throws {
        let p = try output({ $0.cornersEnabled = true; $0.corners = [ProSize(0.25, 0.25), ProSize(0, 0), ProSize(0, 0), ProSize(0, 0)] }, slide: makeSlide([], background: red))
        #expect(p.at(100, 60).r < 0.05, "the corner is empty now"); #expect(p.at(1800, 100).r > 0.9); #expect(p.at(960, 800).r > 0.9)
    }
    @Test func gridShowsOnePart() throws {
        let p = try output(region: CGRect(x: 0.5, y: 0, width: 0.5, height: 1), size: CGSize(width: 96, height: 108), slide: halves)
        #expect(p.at(100, 500).g > 0.9 && p.at(1800, 500).g > 0.9)
    }
    @Test func otherShapesGetBlackBars() throws {
        let p = try output(size: CGSize(width: 120, height: 120), slide: makeSlide([], background: red))
        #expect(p.at(960, 40).r < 0.05); #expect(p.at(960, 540).r > 0.9)
    }
    @Test func blendedEdgesAddUp() throws {
        let white = makeSlide([], background: .white), a = try output(blend: .init(left: 0, right: 0.5), slide: white), b = try output(blend: .init(left: 0.5, right: 0), slide: white)
        for x in stride(from: 60.0, to: 960, by: 100) { // the same spot on the wall, lit by both projectors
            let light = pow(a.at(960 + x, 540).r, 2.2) + pow(b.at(x, 540).r, 2.2)
            #expect(near(light, 1, 0.1), "\(light) at \(x)")
        }
    }
    @Test func colourCorrection() throws {
        let grey = makeSlide([], background: ProColor(0.5, 0.5, 0.5))
        // Half the light of mid grey looks like 0.36, not like 0.25.
        let less = try output({ $0.red = -0.5 }, slide: grey).at(960, 540); #expect(near(less.r, 0.36, 0.03) && near(less.g, 0.5, 0.02), "\(less)")
        let lifted = try output({ $0.black = 1 }, slide: makeSlide([])).at(960, 540); #expect(near(lifted.r, 0.25), "\(lifted)")
        let brighter = try output({ $0.gamma = 1 }, slide: grey).at(960, 540); #expect(near(brighter.g, 0.707))
    }
    @Test func keyIsWhiteWhereThereIsAPicture() throws {
        let p = try output({ $0.alphaKey = true }, slide: makeSlide([colorBox(ProRect(0, 0, 960, 1080), red)]))
        let on = p.at(480, 540), off = p.at(1440, 540)
        #expect(on.r > 0.95 && on.g > 0.95 && on.b > 0.95); #expect(off.r < 0.05 && off.g < 0.05)
    }
    @Test func maskOpening() throws {
        let c = temporaryContext(), id = c.workspace.screens.items[0].id, size = ProSize(1920, 1080)
        var m = MaskArt.empty(size); m.elements = [MaskArt.opening(.ellipse, frame: ProRect(500, 100, 880, 880), canvas: size)]
        c.workspace.masks.items = [MaskSpec(name: "Round", slide: m.raw.encoded())]
        var l = c.look, s = l.screen(id); s.mask = c.workspace.masks.items[0].id; l.screens[id] = s; c.workspace.looks.items = [l]; c.live.lookID = l.id
        let b = try Bench(c); b.put(makeSlide([], background: red)); let p = try b.pixels()
        #expect(p.at(940, 540).r > 0.9, "open in the middle"); for (x, y) in [(40.0, 40.0), (1880, 40), (40, 1040), (1880, 1040), (460, 540), (560, 160)] { #expect(p.at(x, y).r < 0.05, "covered at \(x), \(y)") }
    }
    @Test func openingKeepsItsShapeWhenResized() {
        var e = MaskArt.opening(.rectangle, frame: ProRect(100, 100, 400, 400), canvas: ProSize(1920, 1080))
        MaskArt.resize(&e, to: ProRect(0, 0, 1920, 1080), canvas: ProSize(1920, 1080))
        let xs = e.path.map(\.x); #expect(near(xs.min()!, -1, 1e-6) && near(xs.max()!, 2, 1e-6) && MaskArt.openingShape(e) == .rectangle)
    }
    @Test func delayedFramesComeOutInOrder() throws {
        // What the delayed output does: write into a ring, read the oldest.
        let b = try Bench(), device = b.frames.device, delay = 3, ring = (0...delay).compactMap { _ in FrameRenderer.texture(device, Bench.size) }
        #expect(ring.count == 4)
        var written: [Int] = [], shown: [Int?] = [], slots = [Int?](repeating: nil, count: ring.count)
        for n in 0..<8 { b.frames.render(at: CACurrentMediaTime(), into: ring[n % ring.count]); slots[n % ring.count] = n; written.append(n); shown.append(slots[(n + 1) % ring.count]) }
        #expect(Array(shown.suffix(5)) == [0, 1, 2, 3, 4])
    }
}
@Suite struct Boxes {
    let all = ProSize(1920, 1080)
    @Test func movingSnapsToTheMiddle() {
        let r = BoxMath.moved(ProRect(0, 0, 400, 200), by: CGSize(width: 757, height: 300), in: all, snap: 10); #expect(r.frame.x == 760 && r.x == 960 && r.frame.y == 300 && r.y == nil)
        #expect(BoxMath.moved(ProRect(0, 0, 400, 200), by: CGSize(width: 757, height: 0), in: all, snap: 0).frame.x == 757)
    }
    @Test func resizingKeepsTheOtherEdge() {
        #expect(BoxMath.resized(ProRect(100, 100, 300, 200), handle: 0, by: CGSize(width: 50, height: 20), in: all, snap: 0) == ProRect(150, 120, 250, 180))
        #expect(BoxMath.resized(ProRect(100, 100, 300, 200), handle: 0, by: CGSize(width: 5000, height: 0), in: all, snap: 0).width == 10, "never turns inside out")
        let k = BoxMath.resized(ProRect(0, 0, 400, 200), handle: 4, by: CGSize(width: 200, height: 0), in: all, snap: 0, keepShape: true); #expect(k == ProRect(0, 0, 600, 300))
    }
}
