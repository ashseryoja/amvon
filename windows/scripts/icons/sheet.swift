import AppKit
// Contact sheet of icons, and a word on those that leave 3…21 of the 24 grid.
// sheet <dir> <out.png> <columns> <big px> <names...>
let a = CommandLine.arguments; let dir = a[1], out = a[2], cols = Int(a[3])!, big = CGFloat(Double(a[4])!); let names = Array(a[5...])
let w = max(big + 24, 124), h = big + 74; let rows = (names.count + cols - 1) / cols
let W = Int(w) * cols, H = Int(h) * rows
func rep(_ w: Int, _ h: Int) -> NSBitmapImageRep { NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w, pixelsHigh: h, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)! }
func small(_ im: NSImage, _ s: Int) -> NSBitmapImageRep { let r = rep(s, s); NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r); NSColor.black.setFill(); NSRect(x: 0, y: 0, width: s, height: s).fill(); im.draw(in: NSRect(x: 0, y: 0, width: s, height: s)); NSGraphicsContext.restoreGraphicsState(); return r }
func bounds(_ im: NSImage) -> [Double] {
    let s = 480, r = rep(s, s); NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r); im.draw(in: NSRect(x: 0, y: 0, width: s, height: s)); NSGraphicsContext.restoreGraphicsState()
    var x0 = s, x1 = 0, y0 = s, y1 = 0; let d = r.bitmapData!, n = r.bytesPerRow
    for y in 0..<s { for x in 0..<s where d[y * n + x * 4 + 3] > 127 { x0 = min(x0, x); x1 = max(x1, x + 1); y0 = min(y0, y); y1 = max(y1, y + 1) } }
    return [x0, y0, x1, y1].map { Double($0) * 24 / Double(s) }
}
let r = rep(W, H); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r); let c = NSGraphicsContext.current!
NSColor.black.setFill(); NSRect(x: 0, y: 0, width: W, height: H).fill()
for (i, name) in names.enumerated() {
    let x = CGFloat(i % cols) * w, y = CGFloat(H) - CGFloat(i / cols + 1) * h
    guard let im = NSImage(contentsOfFile: dir + "/" + name + ".svg") else { print("cannot read", name); continue }
    let b = bounds(im), cx = (b[0] + b[2]) / 2 - 12, cy = (b[1] + b[3]) / 2 - 12
    if b[0] < 2.89 || b[1] < 2.89 || b[2] > 21.11 || b[3] > 21.11 { print("outside 3…21:", name, b) } else if abs(cx) > 0.7 || abs(cy) > 0.7 { print("off centre:", name, b) } else if max(b[2] - b[0], b[3] - b[1]) < 14.4 { print("small:", name, b) }
    c.imageInterpolation = .high; im.draw(in: NSRect(x: x + (w - big) / 2, y: y + 66, width: big, height: big))
    c.imageInterpolation = .none
    small(im, 16).draw(in: NSRect(x: x + 8, y: y + 20, width: 48, height: 48)); small(im, 16).draw(in: NSRect(x: x + 64, y: y + 36, width: 16, height: 16)); small(im, 13).draw(in: NSRect(x: x + 92, y: y + 38, width: 13, height: 13))
    let p = NSMutableParagraphStyle(); p.alignment = .center; p.lineBreakMode = .byCharWrapping
    (name as NSString).draw(in: NSRect(x: x + 2, y: y, width: w - 4, height: 22), withAttributes: [.font: NSFont.systemFont(ofSize: name.count > 40 ? 7 : name.count > 21 ? 8 : 10), .foregroundColor: NSColor(white: 0.62, alpha: 1), .paragraphStyle: p])
}
try! r.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
