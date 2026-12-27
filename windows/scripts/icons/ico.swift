// Makes packaging/Amvon.ico and packaging/Presentation.ico (Mac only): swift scripts/icons/ico.swift packaging [sheet.png]
// Small sizes are drawn for their own pixels, not shrunk.
import AppKit

func bitmap(_ n: Int, _ draw: (CGContext, CGFloat) -> Void) -> CGContext {
    let c = CGContext(data: nil, width: n, height: n, bitsPerComponent: 8, bytesPerRow: n * 4, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    draw(c, CGFloat(n))
    return c
}
/// The sign on its stand, in a square of side 1 with y downwards.
func mark(_ c: CGContext, _ box: CGRect, ink: CGColor, paper: CGColor, small: Bool) {
    func bar(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ r: CGFloat, _ color: CGColor) {
        c.setFillColor(color)
        var b = CGRect(x: box.minX + x * box.width, y: box.maxY - (y + h) * box.height, width: w * box.width, height: h * box.height)
        if small { b = CGRect(x: b.minX.rounded(), y: b.minY.rounded(), width: max(1, b.width.rounded()), height: max(1, b.height.rounded())) }
        c.addPath(CGPath(roundedRect: b, cornerWidth: min(r * box.width, b.width / 2), cornerHeight: min(r * box.width, b.height / 2), transform: nil)); c.fillPath()
    }
    bar(0, 0, 1, 0.6, 0.1, ink)
    bar(0.46, 0.55, 0.08, 0.4, 0.02, ink)
    bar(0.22, 0.9, 0.56, 0.09, 0.05, ink)
    bar(0.16, 0.18, 0.68, 0.08, 0.04, paper)
    if !small { bar(0.28, 0.34, 0.44, 0.08, 0.04, paper) } else { bar(0.28, 0.36, 0.44, 0.08, 0.04, paper) }
}
let white = CGColor(gray: 1, alpha: 1), black = CGColor(gray: 0, alpha: 1)
func app(_ n: Int) -> CGContext {
    bitmap(n) { c, s in
        let inset = n <= 32 ? 0 : s * 0.04
        let r = CGRect(x: 0, y: 0, width: s, height: s).insetBy(dx: inset, dy: inset)
        let shape = CGPath(roundedRect: r, cornerWidth: r.width * 0.22, cornerHeight: r.width * 0.22, transform: nil)
        c.addPath(shape); c.clip()
        let g = CGGradient(colorsSpace: nil, colors: [CGColor(gray: 0.2, alpha: 1), black] as CFArray, locations: [0, 0.75])!
        c.drawLinearGradient(g, start: CGPoint(x: 0, y: s), end: .zero, options: [])
        c.resetClip()
        // A fine edge, so that it is seen on a dark taskbar.
        c.addPath(CGPath(roundedRect: r.insetBy(dx: 0.5, dy: 0.5), cornerWidth: r.width * 0.21, cornerHeight: r.width * 0.21, transform: nil))
        c.setStrokeColor(CGColor(gray: 1, alpha: 0.28)); c.setLineWidth(1); c.strokePath()
        let w = n <= 32 ? (s * 0.68).rounded() : s * 0.52
        let x = ((s - w) / 2).rounded(), h = n <= 32 ? (w * 0.95).rounded() : w * 0.95
        mark(c, CGRect(x: x, y: ((s - h) / 2).rounded(), width: w, height: h), ink: white, paper: black, small: n <= 32)
    }
}
func page(_ n: Int) -> CGContext {
    bitmap(n) { c, s in
        let w = (s * 0.76).rounded(), x = ((s - w) / 2).rounded(), fold = (s * 0.24).rounded()
        let p = CGMutablePath()
        p.move(to: CGPoint(x: x, y: s * 0.02)); p.addLine(to: CGPoint(x: x, y: s * 0.98)); p.addLine(to: CGPoint(x: x + w - fold, y: s * 0.98)); p.addLine(to: CGPoint(x: x + w, y: s * 0.98 - fold)); p.addLine(to: CGPoint(x: x + w, y: s * 0.02)); p.closeSubpath()
        c.addPath(p); c.setFillColor(CGColor(gray: 0.97, alpha: 1)); c.fillPath()
        c.addPath(p); c.setStrokeColor(CGColor(gray: 0.55, alpha: 1)); c.setLineWidth(max(1, s / 128)); c.strokePath()
        c.move(to: CGPoint(x: x + w - fold, y: s * 0.98)); c.addLine(to: CGPoint(x: x + w - fold, y: s * 0.98 - fold)); c.addLine(to: CGPoint(x: x + w, y: s * 0.98 - fold)); c.closePath()
        c.setFillColor(CGColor(gray: 0.75, alpha: 1)); c.fillPath()
        let m = (w * 0.66).rounded()
        mark(c, CGRect(x: (s - m) / 2, y: (s * 0.14).rounded(), width: m, height: (m * 0.95).rounded()), ink: black, paper: white, small: n <= 32)
    }
}
func u16(_ v: Int) -> Data { withUnsafeBytes(of: UInt16(v).littleEndian) { Data($0) } }
func u32(_ v: Int) -> Data { withUnsafeBytes(of: UInt32(v).littleEndian) { Data($0) } }
/// Up to 128 as plain pixels, which every version of Windows and its tools read; 256 as PNG.
func entry(_ c: CGContext) -> Data {
    let n = c.width
    if n >= 256 { return NSBitmapImageRep(cgImage: c.makeImage()!).representation(using: .png, properties: [:])! }
    var d = Data()
    for v in [40, n, n * 2] { d.append(u32(v)) }
    d.append(u16(1)); d.append(u16(32))
    for v in [0, n * n * 4, 0, 0, 0, 0] { d.append(u32(v)) }
    let p = c.data!.assumingMemoryBound(to: UInt8.self)
    for y in (0..<n).reversed() { for x in 0..<n {
        let q = p + y * c.bytesPerRow + x * 4, a = Int(q[3])
        func v(_ i: Int) -> UInt8 { a == 0 ? 0 : UInt8(min(255, (Int(q[i]) * 255 + a / 2) / a)) }
        d.append(contentsOf: [v(2), v(1), v(0), q[3]])
    } }
    d.append(Data(count: (n + 31) / 32 * 4 * n))
    return d
}
let out = URL(fileURLWithPath: CommandLine.arguments[1])
for (name, draw) in [("Amvon", app), ("Presentation", page)] {
    let sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256], images = sizes.map { entry(draw($0)) }
    var d = Data(), at = 6 + 16 * sizes.count
    for v in [0, 1, sizes.count] { d.append(u16(v)) }
    for (n, i) in zip(sizes, images) { d.append(contentsOf: [UInt8(n % 256), UInt8(n % 256), 0, 0]); d.append(u16(1)); d.append(u16(32)); d.append(u32(i.count)); d.append(u32(at)); at += i.count }
    images.forEach { d.append($0) }
    try d.write(to: out.appendingPathComponent(name + ".ico"))
}
if CommandLine.arguments.count > 2 {   // a sheet to look at
    let c = CGContext(data: nil, width: 900, height: 560, bitsPerComponent: 8, bytesPerRow: 3600, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    c.setFillColor(CGColor(gray: 0.12, alpha: 1)); c.fill([CGRect(x: 0, y: 0, width: 900, height: 280)]); c.setFillColor(CGColor(gray: 0.95, alpha: 1)); c.fill([CGRect(x: 0, y: 280, width: 900, height: 280)])
    c.interpolationQuality = .none
    for (row, draw) in [app, page].enumerated() { var x = 10; for n in [16, 24, 32, 48, 256] { let k = n <= 32 ? 4 : n == 48 ? 2 : 1; c.draw(draw(n).makeImage()!, in: CGRect(x: x, y: 10 + row * 280, width: n * k, height: n * k)); x += n * k + 20 } }
    try NSBitmapImageRep(cgImage: c.makeImage()!).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: CommandLine.arguments[2]))
}
