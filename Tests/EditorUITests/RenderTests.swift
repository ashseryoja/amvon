import AppKit
import Testing
import Core
import ProFormat
@testable import Render

func styledRTF(_ s: String, _ font: String = "Helvetica", _ size: Double = 80, _ color: ProColor = .white) -> Data { NSAttributedString(string: s, attributes: RichText.attributes(font: font, size: size, color: color)).rtfData! }
func textBox(_ name: String, _ text: String, _ f: ProRect = ProRect(0, 0, 400, 200), size: Double = 80) -> ProElement { ProElement(name: name, frame: f, rtf: styledRTF(text, "Helvetica", size)) }
func solid(_ f: ProRect, _ c: ProColor = ProColor(1, 0, 0)) -> ProElement { var e = ProElement(name: "Shape", frame: f); e.fillEnabled = true; e.fill(with: c); return e }

/// Colours of a drawn slide, by slide coordinates.
struct Picture {
    let rep: NSBitmapImageRep, k: Double
    init(_ e: [ProElement], size: ProSize = ProSize(400, 200), scale: Double = 1, renderer: SlideRenderer = SlideRenderer()) {
        var s = ProSlide(size: size); s.elements = e
        rep = NSBitmapImageRep(cgImage: renderer.image(s, pixels: CGSize(width: size.width * scale, height: size.height * scale))!); k = scale
    }
    subscript(_ x: Double, _ y: Double) -> ProColor {
        let i = Int(y * k) * rep.bytesPerRow + Int(x * k) * 4, d = rep.bitmapData!, a = Double(d[i + 3]) / 255
        return a == 0 ? ProColor(0, 0, 0, 0) : ProColor(Double(d[i]) / 255 / a, Double(d[i + 1]) / 255 / a, Double(d[i + 2]) / 255 / a, a)
    }
    /// Number of visible points in an area.
    func ink(_ x: Range<Int>, _ y: Range<Int>) -> Int { y.reduce(0) { n, y in n + x.filter { self[Double($0), Double(y)].a > 0.5 }.count } }
}

@Suite struct Shapes {
    @Test(arguments: [ProShape.rectangle, .ellipse, .triangle, .rightTriangle, .rhombus, .star(points: 5, inner: 0.4), .polygon(sides: 6), .arrow(x: 0.6, y: 0.25), .doubleArrow(x: 0.75, y: 0.25), .rounded(0.2)])
    func roundTrips(_ s: ProShape) throws {
        var e = solid(ProRect(10, 10, 200, 100)); e.raw.edit([1, 8]) { $0.set(99, string: "future") }
        e.setShape(s)
        let r = ProElement(raw: try WireMessage(data: e.raw.encoded()))
        #expect(r.shape == s); #expect(r.raw.at(1, 8)?.string(99) == "future"); #expect(r.isPathClosed)
        let b = SlideRenderer.path(r, in: CGRect(x: 10, y: 10, width: 200, height: 100)).boundingBoxOfPath
        #expect(abs(b.minX - 10) < 0.5 && abs(b.maxX - 210) < 0.5 && abs(b.minY - 10) < 0.5 && abs(b.maxY - 110) < 0.5)
    }
    @Test func cornerRadiusIsAPartOfTheShorterSide() {
        var e = solid(ProRect(0, 0, 400, 200)); e.setShape(.rounded(0.5))
        let p = Picture([e])
        #expect(p[2, 2].a == 0); #expect(p[100, 2].a > 0.9); #expect(p[60, 2].a == 0 || p[40, 10].a == 0); #expect(p[200, 100].a == 1)
        #expect(abs(e.path[0].x - 0.25) < 0.001) // 0.5 × 200 = 100 points of 400
        e.setFrame(ProRect(0, 0, 200, 200)); #expect(abs(e.path[0].x - 0.5) < 0.001)
    }
    @Test func openPathStaysOpen() {
        var e = solid(ProRect(0, 0, 400, 200)); e.fillEnabled = false; e.strokeEnabled = true; e.strokeWidth = 6
        let pts = [(0.1, 0.1), (0.9, 0.1), (0.9, 0.9)].map { ProPathPoint(x: $0.0, y: $0.1, inX: $0.0, inY: $0.1, outX: $0.0, outY: $0.1) }
        e.setPath(pts, closed: false); #expect(!e.isPathClosed); #expect(Picture([e])[200, 100].a == 0)
        e.setPath(pts, closed: true); #expect(Picture([e])[200, 100].a > 0.5)
    }
    @Test func mirrorsAndRotates() {
        var e = solid(ProRect(0, 0, 400, 200)); e.setShape(.rightTriangle)
        #expect(Picture([e])[20, 180].a == 1); #expect(Picture([e])[380, 20].a == 0)
        e.flippedHorizontally = true
        #expect(Picture([e])[20, 180].a == 1 ? false : true); #expect(Picture([e])[380, 180].a == 1); #expect(e.raw.message(1)?.int(15) == 2)
        e.flippedVertically = true; #expect(Picture([e])[380, 20].a == 1); #expect(e.raw.message(1)?.int(15) == 3)
        e.flippedHorizontally = false; e.flippedVertically = false; #expect(e.raw.message(1)?.has(15) == false)
        var r = solid(ProRect(100, 80, 200, 40)); r.rotation = 90; #expect(Picture([r])[200, 20].a == 1); #expect(Picture([r])[110, 100].a == 0)
    }
    @Test func featherSoftensInsideOnly() {
        var e = solid(ProRect(50, 50, 300, 100)); e.feather = ProFeather(isEnabled: true, style: .inside, radius: 1)
        let p = Picture([e])
        #expect(p[200, 100].a > 0.85); #expect(p[200, 53].a < 0.3); #expect(p[200, 75].a > 0.2 && p[200, 75].a < 0.8); #expect(p[200, 45].a == 0)
        e.feather.style = .outside; #expect(Picture([e])[200, 45].a > 0.3)
    }
    @Test func dashesLeaveGaps() {
        var e = solid(ProRect(20, 20, 360, 160)); e.fillEnabled = false; e.strokeEnabled = true; e.strokeWidth = 4; e.strokeStyle = 3
        let p = Picture([e]), row = (40..<360).map { p[Double($0), 20].a > 0.5 }
        #expect(row.contains(true) && row.contains(false)); e.strokeStyle = 0; #expect(e.raw.at(1, 10)?.has(1) == false)
    }
}
@Suite struct Fills {
    @Test func gradientWithoutPositionsIsSpread() {
        var raw = ProGradient(angle: 0, stops: [.init(ProColor(1, 0, 0), 0), .init(ProColor(0, 0, 1), 1)]).raw(over: nil)
        raw.set(4, messages: raw.messages(4).map { var m = $0; m.set(2, nil); return m })
        var e = solid(ProRect(0, 0, 400, 200)); e.raw.edit([1, 9]) { $0.set(1, nil); $0.set(2, message: raw) }
        let p = Picture([e]); #expect(p[5, 100].r > 0.9); #expect(p[395, 100].b > 0.9); #expect(abs(p[200, 100].r - 0.5) < 0.1)
    }
    @Test func gradientKeepsUnknownFieldsAndReplacesColour() {
        var e = solid(ProRect(0, 0, 400, 200)); e.fillGradient = ProGradient()
        #expect(e.fillColor == nil); #expect(e.fillEnabled)
        e.raw.edit([1, 9, 2]) { $0.set(77, string: "x") }; e.fillGradient?.angle = 45
        #expect(e.raw.at(1, 9, 2)?.string(77) == "x"); #expect(e.fillGradient?.angle == 45)
        e.fill(with: .white); #expect(e.fillGradient == nil)
    }
    @Test func pictureScalingFollowsItsSettings() {
        let c = CGContext(data: nil, width: 100, height: 100, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        c.setFillColor(CGColor(srgbRed: 0, green: 1, blue: 0, alpha: 1)); c.fill(CGRect(x: 0, y: 0, width: 100, height: 100)); c.setFillColor(CGColor(srgbRed: 1, green: 0, blue: 0, alpha: 1)); c.fill(CGRect(x: 0, y: 50, width: 50, height: 50)) // red at the top left
        let img = c.makeImage()!; var r = SlideRenderer(); r.image = { _ in img }
        var m = ProMedia(url: URL(fileURLWithPath: "/x.png"), content: .image), e = solid(ProRect(0, 0, 400, 200))
        e.fill(with: m); var p = Picture([e], renderer: r); #expect(p[20, 100].a == 0); #expect(p[110, 20].r > 0.9); #expect(p[290, 20].g > 0.9)
        m.scaling = .stretch; e.fill(with: m); p = Picture([e], renderer: r); #expect(p[20, 20].r > 0.9); #expect(p[20, 180].g > 0.9)
        m.scaling = .fill; e.fill(with: m); p = Picture([e], renderer: r); #expect(p[20, 100 - 20].r > 0.9 && p[395, 195].g > 0.9)
        m.scaling = .fit; m.alignment = 1; m.flippedHorizontally = true; e.fill(with: m); p = Picture([e], renderer: r); #expect(p[20, 20].g > 0.9); #expect(p[180, 20].r > 0.9)
        #expect(ProMedia(raw: m.raw).flippedHorizontally && m.raw.at(5, 1)?.int(2) == 1)
    }
}
@Suite struct TextDrawing {
    @Test func lineBackgroundFollowsTheLines() {
        var e = textBox("", "HHHH\nHH", size: 60); e.fillEnabled = true; e.fill(with: ProColor(0, 0, 1))
        var b = ProLineBackground(); b.isEnabled = true; e.lineBackground = b
        let rows = TextLayout(e).lines(); #expect(rows.count == 2)
        var p = Picture([e]); #expect(p[2, rows[0].midY].b > 0.9); #expect(p[2, 5].a == 0)
        b.style = .lineWidth; e.lineBackground = b; p = Picture([e]); #expect(p[2, rows[0].midY].a == 0); #expect(p[rows[1].minX + 1, rows[1].minY + 2].b > 0.9); #expect(p[rows[0].minX + 2, rows[1].midY].a == 0)
        b.style = .longestLine; e.lineBackground = b; #expect(Picture([e])[rows[0].minX + 2, rows[1].midY].b > 0.9)
        b.addedWidth = 40; b.shiftY = 3; e.lineBackground = b; #expect(ProElement(raw: e.raw).lineBackground == b); #expect(Picture([e])[rows[0].minX - 10, rows[0].midY].b > 0.9)
    }
    @Test func gradientTextTakesItsColours() {
        var e = textBox("", "HHHHHH", size: 100)
        let s = NSMutableAttributedString(attributedString: RichText.parse(e.rtf)); s.addAttribute(.proFill, value: ProTextFill.gradient(ProGradient(angle: 0, stops: [.init(ProColor(1, 0, 0), 0), .init(ProColor(0, 0, 1), 1)]), acrossSlide: true), range: s.fullRange)
        RichText.store(s, in: &e)
        let p = Picture([e]); var left = 0, right = 0
        for y in 60..<140 { for x in 0..<60 where p[Double(x), Double(y)].a > 0.9 { if p[Double(x), Double(y)].r > 0.7 { left += 1 } }; for x in 340..<400 where p[Double(x), Double(y)].a > 0.9 { if p[Double(x), Double(y)].b > 0.7 { right += 1 } } }
        #expect(left > 50); #expect(right > 50); #expect(p[5, 5].a == 0)
        #expect(RichText.wholeFill(e) != nil); #expect(e.textColor == nil)
    }
    @Test func cutOutTextOpensTheShape() {
        var e = textBox("", "HHHHHHHH", size: 150); e.fillEnabled = true; e.fill(with: ProColor(0, 1, 0))
        let whole = Picture([e]).ink(0..<400, 0..<200)
        let s = NSMutableAttributedString(attributedString: RichText.parse(e.rtf)); s.addAttribute(.proFill, value: ProTextFill.cutOut, range: s.fullRange); RichText.store(s, in: &e)
        #expect(whole == 80_000); #expect(Picture([e]).ink(0..<400, 0..<200) < 70_000)
    }
    @Test func marginsMoveText() {
        var e = textBox("", "H", ProRect(0, 0, 400, 200), size: 60); e.verticalAlignment = .top; let before = TextLayout(e)
        e.margins = ProInsets(left: 100, top: 40); let after = TextLayout(e)
        #expect(after.top == before.top + 40); #expect(after.area.minX == 100); #expect(ProElement(raw: e.raw).margins == ProInsets(left: 100, top: 40))
    }
    @Test func growingBoxFitsItsText() { var e = textBox("", "a\nb\nc\nd\ne"); e.textScaling = .container; #expect(TextLayout(e).frame.height > 400); #expect(!RichText.overflows(e)); e.textScaling = .none; #expect(RichText.overflows(e)) }
}
