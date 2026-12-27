import AppKit
import CoreImage
import Core
import ProFormat

enum Geometry {
    /// The perspective that moves the corners of a `size` rectangle by `offsets` (top left, top right, bottom right, bottom left, as fractions; right and down are positive).
    static func cornerPin(_ offsets: [ProSize], size: CGSize) -> CATransform3D {
        guard offsets.count == 4, offsets.contains(where: { $0.width != 0 || $0.height != 0 }), size.width > 0, size.height > 0 else { return CATransform3DIdentity }
        let w = size.width, h = size.height
        func p(_ x: Double, _ y: Double, _ o: ProSize) -> CGPoint { CGPoint(x: x + o.width * w, y: y - o.height * h) }
        // Unit square corners (0,0) (1,0) (1,1) (0,1), counted from the bottom left.
        let a = p(0, 0, offsets[3]), b = p(w, 0, offsets[2]), c = p(w, h, offsets[1]), d = p(0, h, offsets[0])
        let dx1 = b.x - c.x, dx2 = d.x - c.x, dx3 = a.x - b.x + c.x - d.x, dy1 = b.y - c.y, dy2 = d.y - c.y, dy3 = a.y - b.y + c.y - d.y
        let det = dx1 * dy2 - dx2 * dy1
        guard abs(det) > 1e-6 else { return CATransform3DIdentity }
        let g = (dx3 * dy2 - dx2 * dy3) / det, k = (dx1 * dy3 - dx3 * dy1) / det
        var m = CATransform3DIdentity
        m.m11 = (b.x - a.x + g * b.x) / w; m.m12 = (b.y - a.y + g * b.y) / w; m.m14 = g / w
        m.m21 = (d.x - a.x + k * d.x) / h; m.m22 = (d.y - a.y + k * d.y) / h; m.m24 = k / h
        m.m41 = a.x; m.m42 = a.y
        return m
    }
    static func apply(_ m: CATransform3D, to p: CGPoint) -> CGPoint {
        let w = m.m14 * p.x + m.m24 * p.y + m.m44
        return CGPoint(x: (m.m11 * p.x + m.m21 * p.y + m.m41) / w, y: (m.m12 * p.x + m.m22 * p.y + m.m42) / w)
    }
    /// The largest rectangle of the given shape inside `size`, centred on whole points.
    static func fit(_ aspect: Double, in size: CGSize) -> CGRect {
        guard size.width > 0, size.height > 0, aspect > 0 else { return .zero }
        let w = min(size.width, size.height * aspect), h = min(size.height, size.width / aspect)
        // A rounding difference of a pixel is not worth a black line at the edge.
        let r = CGRect(x: (size.width - w) / 2, y: (size.height - h) / 2, width: w, height: h)
        return r.minX < 1.01 && r.minY < 1.01 ? CGRect(origin: .zero, size: size) : r
    }

    /// Colour correction for one output; empty when nothing is changed. Core Image works in linear light, the way a projector's brightness adds up.
    static func filters(_ t: OutputTarget) -> [CIFilter] {
        var out: [CIFilter] = []
        if t.alphaKey {
            // White where there is a picture, black where there is none.
            let f = CIFilter(name: "CIColorMatrix")!, alpha = CIVector(x: 0, y: 0, z: 0, w: 1), none = CIVector(x: 0, y: 0, z: 0, w: 0)
            for k in ["inputRVector", "inputGVector", "inputBVector"] { f.setValue(alpha, forKey: k) }
            f.setValue(none, forKey: "inputAVector"); f.setValue(CIVector(x: 0, y: 0, z: 0, w: 1), forKey: "inputBiasVector")
            return [f]
        }
        if t.gamma != 0 {
            let f = CIFilter(name: "CIGammaAdjust")!; f.setValue(pow(2, -t.gamma), forKey: "inputPower"); out.append(f)
        }
        if t.red != 0 || t.green != 0 || t.blue != 0 || t.black != 0 {
            let f = CIFilter(name: "CIColorMatrix")!, b = t.black * 0.05 // full strength lifts black to a quarter of the scale as people see it
            func gain(_ v: Double) -> Double { (1 + v) * (1 - b) }
            f.setValue(CIVector(x: gain(t.red), y: 0, z: 0, w: 0), forKey: "inputRVector"); f.setValue(CIVector(x: 0, y: gain(t.green), z: 0, w: 0), forKey: "inputGVector"); f.setValue(CIVector(x: 0, y: 0, z: gain(t.blue), w: 0), forKey: "inputBVector")
            f.setValue(CIVector(x: b, y: b, z: b, w: 0), forKey: "inputBiasVector")
            out.append(f)
        }
        return out
    }
    /// Darkens one edge so that two overlapping projectors together are as bright as one.
    static func ramp(_ width: Double, _ size: CGSize, onLeft: Bool) -> CALayer? {
        guard width > 0 else { return nil }
        let g = CAGradientLayer(), steps = 24
        g.frame = CGRect(x: onLeft ? 0 : size.width * (1 - width), y: 0, width: size.width * width, height: size.height)
        g.startPoint = CGPoint(x: onLeft ? 0 : 1, y: 0.5); g.endPoint = CGPoint(x: onLeft ? 1 : 0, y: 0.5)
        // Light adds up, pixel values do not: a projector's light grows with the value to the power of 2.2.
        g.colors = (0...steps).map { CGColor(gray: 0, alpha: 1 - pow(Double($0) / Double(steps), 1 / 2.2)) }
        g.locations = (0...steps).map { NSNumber(value: Double($0) / Double(steps)) }
        return g
    }
}

/// Pictures for setting up displays and projectors.
enum TestPattern: String, CaseIterable, Identifiable {
    case grid, bars, ramp, white, black, red, green, blue
    var id: String { rawValue }
    var title: String { switch self { case .grid: "Grid and circles"; case .bars: "Colour bars"; case .ramp: "Grey steps"; case .white: "White"; case .black: "Black"; case .red: "Red"; case .green: "Green"; case .blue: "Blue" } }

    func image(_ size: ProSize, name: String) -> CGImage? {
        let k = min(1, 3840 / max(size.width, size.height, 1)), w = max(16, size.width * k), h = max(16, size.height * k), all = CGRect(x: 0, y: 0, width: w.rounded(), height: h.rounded())
        guard let c = CGContext(data: nil, width: Int(all.width), height: Int(all.height), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        func fill(_ r: Double, _ g: Double, _ b: Double, _ rect: CGRect? = nil) { c.setFillColor(CGColor(srgbRed: r, green: g, blue: b, alpha: 1)); c.fill(rect ?? all) }
        switch self {
        case .white: fill(1, 1, 1)
        case .black: fill(0, 0, 0)
        case .red: fill(1, 0, 0)
        case .green: fill(0, 1, 0)
        case .blue: fill(0, 0, 1)
        case .ramp:
            for i in 0..<16 { let v = Double(i) / 15; fill(v, v, v, CGRect(x: all.width * Double(i) / 16, y: all.height / 2, width: all.width / 16 + 1, height: all.height / 2)) }
            for x in 0..<Int(all.width) { let v = Double(x) / all.width; fill(v, v, v, CGRect(x: Double(x), y: 0, width: 1, height: all.height / 2)) }
        case .bars:
            let row = [(0.75, 0.75, 0.75), (0.75, 0.75, 0), (0, 0.75, 0.75), (0, 0.75, 0), (0.75, 0, 0.75), (0.75, 0, 0), (0, 0, 0.75)]
            for (i, p) in row.enumerated() { fill(p.0, p.1, p.2, CGRect(x: all.width * Double(i) / 7, y: all.height * 0.3, width: all.width / 7 + 1, height: all.height * 0.7)) }
            for (i, v) in [0, 0.03, 0.06, 0.1, 0.9, 0.95, 1].enumerated() { fill(v, v, v, CGRect(x: all.width * Double(i) / 7, y: 0, width: all.width / 7 + 1, height: all.height * 0.3)) }
        case .grid:
            fill(0.05, 0.05, 0.06)
            let step = all.height / 12, line = max(1, all.height / 540)
            c.setStrokeColor(CGColor(gray: 1, alpha: 0.35)); c.setLineWidth(line)
            for i in stride(from: all.midX.truncatingRemainder(dividingBy: step), through: all.width, by: step) { c.move(to: CGPoint(x: i, y: 0)); c.addLine(to: CGPoint(x: i, y: all.height)) }
            for i in stride(from: 0, through: all.height, by: step) { c.move(to: CGPoint(x: 0, y: i)); c.addLine(to: CGPoint(x: all.width, y: i)) }
            c.strokePath()
            c.setStrokeColor(CGColor(gray: 1, alpha: 1)); c.setLineWidth(line * 2); c.stroke(all.insetBy(dx: line, dy: line))
            func circle(_ x: Double, _ y: Double, _ r: Double) { c.strokeEllipse(in: CGRect(x: x - r, y: y - r, width: r * 2, height: r * 2)) }
            circle(all.midX, all.midY, all.height * 0.42)
            for (x, y) in [(0.0, 0.0), (1, 0), (0, 1), (1, 1)] { circle(x * (all.width - 3 * step) + 1.5 * step, y * (all.height - 3 * step) + 1.5 * step, step) }
            c.move(to: CGPoint(x: all.midX, y: 0)); c.addLine(to: CGPoint(x: all.midX, y: all.height)); c.move(to: CGPoint(x: 0, y: all.midY)); c.addLine(to: CGPoint(x: all.width, y: all.midY)); c.strokePath()
            label("\(name)\n\(Int(size.width)) × \(Int(size.height))", in: c, all)
        }
        return c.makeImage()
    }
    private func label(_ s: String, in c: CGContext, _ all: CGRect) {
        let p = NSMutableParagraphStyle(); p.alignment = .center
        let t = NSAttributedString(string: s, attributes: [.font: NSFont.systemFont(ofSize: all.height * 0.06, weight: .semibold), .foregroundColor: NSColor.white, .paragraphStyle: p]), size = t.size(), r = CGRect(x: all.midX - size.width / 2, y: all.midY - size.height / 2, width: size.width, height: size.height)
        c.setFillColor(CGColor(srgbRed: 0.05, green: 0.05, blue: 0.06, alpha: 1)); c.fill(r.insetBy(dx: -all.height * 0.03, dy: -all.height * 0.02))
        NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(cgContext: c, flipped: false); t.draw(in: r); NSGraphicsContext.restoreGraphicsState()
    }
}
