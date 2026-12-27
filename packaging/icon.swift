import AppKit
// Draws the app icon: a lit slide on a lectern.  swift packaging/icon.swift <out.iconset>
let out = URL(fileURLWithPath: CommandLine.arguments[1]); try! FileManager.default.createDirectory(at: out, withIntermediateDirectories: true)
func gray(_ w: CGFloat, _ a: CGFloat = 1) -> CGColor { CGColor(gray: w, alpha: a) }
func gradient(_ c: CGContext, _ colors: [CGColor], _ a: CGPoint, _ b: CGPoint) { c.drawLinearGradient(CGGradient(colorsSpace: nil, colors: colors as CFArray, locations: nil)!, start: a, end: b, options: [.drawsBeforeStartLocation, .drawsAfterEndLocation]) }
func rounded(_ r: CGRect, _ radius: CGFloat) -> CGPath { CGPath(roundedRect: r, cornerWidth: radius, cornerHeight: radius, transform: nil) }
func draw(_ px: Int) -> Data {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: px, pixelsHigh: px, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    let c = NSGraphicsContext(bitmapImageRep: rep)!.cgContext; c.scaleBy(x: CGFloat(px) / 1024, y: CGFloat(px) / 1024)
    let tile = CGRect(x: 100, y: 100, width: 824, height: 824), shape = rounded(tile, 186)
    c.saveGState(); c.setShadow(offset: CGSize(width: 0, height: -10), blur: 24, color: gray(0, 0.45)); c.addPath(shape); c.setFillColor(gray(0)); c.fillPath(); c.restoreGState()
    c.saveGState(); c.addPath(shape); c.clip()
    gradient(c, [gray(0.17), gray(0.03), gray(0)], CGPoint(x: 512, y: 924), CGPoint(x: 512, y: 200))
    // light falling from the slide
    c.drawRadialGradient(CGGradient(colorsSpace: nil, colors: [gray(1, 0.20), gray(1, 0)] as CFArray, locations: nil)!, startCenter: CGPoint(x: 512, y: 590), startRadius: 0, endCenter: CGPoint(x: 512, y: 590), endRadius: 400, options: [])
    c.restoreGState()
    c.addPath(rounded(tile.insetBy(dx: 3, dy: 3), 183)); c.setLineWidth(6); c.replacePathWithStrokedPath(); c.saveGState(); c.clip(); gradient(c, [gray(1, 0.42), gray(1, 0.08), gray(1, 0.14)], CGPoint(x: 512, y: 924), CGPoint(x: 512, y: 100)); c.restoreGState()
    // slide
    let slide = CGRect(x: 262, y: 452, width: 500, height: 290)
    c.saveGState(); c.setShadow(offset: .zero, blur: 70, color: gray(1, 0.35)); c.addPath(rounded(slide, 52)); c.setFillColor(gray(1)); c.fillPath(); c.restoreGState()
    c.setFillColor(gray(0.04)); for r in [CGRect(x: 342, y: 616, width: 340, height: 40), CGRect(x: 402, y: 538, width: 220, height: 40)] { c.addPath(rounded(r, 20)); c.fillPath() }
    // lectern
    c.setFillColor(gray(1)); for r in [CGRect(x: 490, y: 300, width: 44, height: 160), CGRect(x: 372, y: 270, width: 280, height: 44)] { c.addPath(rounded(r, 22)); c.fillPath() }
    return rep.representation(using: .png, properties: [:])!
}
for s in [16, 32, 128, 256, 512] { try! draw(s).write(to: out.appendingPathComponent("icon_\(s)x\(s).png")); try! draw(s * 2).write(to: out.appendingPathComponent("icon_\(s)x\(s)@2x.png")) }
