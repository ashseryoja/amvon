import AppKit
import ProFormat
import Render

/// Which side or corner of a box is being pulled: −1, 0 or 1 in each direction.
struct Handle: Hashable {
    var dx: Int, dy: Int
    static let all = [(-1, -1), (0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0)].map { Handle(dx: $0.0, dy: $0.1) }
    func point(in r: CGRect) -> CGPoint { CGPoint(x: r.midX + Double(dx) * r.width / 2, y: r.midY + Double(dy) * r.height / 2) }
}
extension CGPoint {
    static func + (a: CGPoint, b: CGPoint) -> CGPoint { CGPoint(x: a.x + b.x, y: a.y + b.y) }
    static func - (a: CGPoint, b: CGPoint) -> CGPoint { CGPoint(x: a.x - b.x, y: a.y - b.y) }
    func turned(_ degrees: Double) -> CGPoint { applying(CGAffineTransform(rotationAngle: degrees * .pi / 180)) }
    func distance(_ o: CGPoint) -> Double { hypot(x - o.x, y - o.y) }
}
extension ProRect { init(_ r: CGRect) { self.init(r.minX, r.minY, r.width, r.height) } }

enum Geometry {
    /// The box after pulling a handle to `p`. The opposite side stays where it is, also when the box is turned.
    static func resize(_ f: CGRect, rotation: Double, _ h: Handle, to p: CGPoint, keepsRatio: Bool, fromCenter: Bool) -> CGRect {
        let c = CGPoint(x: f.midX, y: f.midY), q = (p - c).turned(-rotation), w = max(f.width, 1), t = max(f.height, 1)
        var x0 = -w / 2, x1 = w / 2, y0 = -t / 2, y1 = t / 2
        if h.dx > 0 { x1 = q.x } else if h.dx < 0 { x0 = q.x }
        if h.dy > 0 { y1 = q.y } else if h.dy < 0 { y0 = q.y }
        if fromCenter { if h.dx != 0 { let half = max(0.5, Double(h.dx) * q.x); x0 = -half; x1 = half }; if h.dy != 0 { let half = max(0.5, Double(h.dy) * q.y); y0 = -half; y1 = half } }
        var nw = max(1, x1 - x0), nh = max(1, y1 - y0)
        if keepsRatio {
            let k = h.dx != 0 && h.dy != 0 ? max(nw / w, nh / t) : h.dx != 0 ? nw / w : nh / t
            nw = max(1, w * k); nh = max(1, t * k)
            if h.dx == 0 { x0 = -nw / 2; x1 = nw / 2 }; if h.dy == 0 { y0 = -nh / 2; y1 = nh / 2 }
        }
        if fromCenter { x0 = -nw / 2; x1 = nw / 2; y0 = -nh / 2; y1 = nh / 2 } else {
            if h.dx < 0 { x0 = x1 - nw } else { x1 = x0 + nw }
            if h.dy < 0 { y0 = y1 - nh } else { y1 = y0 + nh }
        }
        let m = CGPoint(x: (x0 + x1) / 2, y: (y0 + y1) / 2).turned(rotation) + c
        return CGRect(x: m.x - nw / 2, y: m.y - nh / 2, width: nw, height: nh)
    }
    /// Places `f` in the new group box the way it stood in the old one.
    static func rescale(_ f: CGRect, from a: CGRect, to b: CGRect) -> CGRect {
        let kx = b.width / max(a.width, 0.001), ky = b.height / max(a.height, 0.001)
        return CGRect(x: b.minX + (f.minX - a.minX) * kx, y: b.minY + (f.minY - a.minY) * ky, width: max(1, f.width * kx), height: max(1, f.height * ky))
    }

    struct Targets { var x: [Double], y: [Double], grid: Double? }
    /// Shift that puts one of `edges` on the nearest target, and that target.
    static func snap(_ edges: [Double], _ targets: [Double], grid: Double?, within d: Double) -> (shift: Double, line: Double?) {
        var best: (Double, Double)?
        for e in edges { for t in targets where abs(t - e) <= d && abs(t - e) < abs(best?.0 ?? .infinity) { best = (t - e, t) } }
        if let best { return best }
        if let grid, grid > 0, let e = edges.first { let t = (e / grid).rounded() * grid; if abs(t - e) <= max(d, grid / 2) { return (t - e, nil) } }
        return (0, nil)
    }

    /// Fewer points for a hand-drawn line, then a smooth curve through them.
    static func smooth(_ raw: [CGPoint], tolerance: Double, closed: Bool) -> [ProPathPoint] {
        func thin(_ p: ArraySlice<CGPoint>) -> [CGPoint] {
            guard let a = p.first, let b = p.last, p.count > 2 else { return Array(p) }
            let len = max(a.distance(b), 1e-6); var far = 0.0, at = p.startIndex
            for i in p.indices { let q = p[i], d = a.distance(b) < 1e-6 ? q.distance(a) : abs((b.x - a.x) * (a.y - q.y) - (a.x - q.x) * (b.y - a.y)) / len; if d > far { far = d; at = i } }
            return far <= tolerance ? [a, b] : thin(p[p.startIndex...at]).dropLast() + thin(p[at..<p.endIndex])
        }
        var p = thin(raw[...]); if closed, p.count > 3, p.first!.distance(p.last!) < tolerance * 8 { p.removeLast() }
        guard p.count > 2 else { return p.map { ProPathPoint($0.x, $0.y) } }
        return p.indices.map { i in
            let before = closed ? p[(i - 1 + p.count) % p.count] : p[max(0, i - 1)], after = closed ? p[(i + 1) % p.count] : p[min(p.count - 1, i + 1)], c = p[i], d = after - before
            let len = max(hypot(d.x, d.y), 1e-6), u = CGPoint(x: d.x / len, y: d.y / len), a = c.distance(before) / 3, b = c.distance(after) / 3
            return ProPathPoint(x: c.x, y: c.y, inX: c.x - u.x * a, inY: c.y - u.y * a, outX: c.x + u.x * b, outY: c.y + u.y * b)
        }
    }
}

extension ProElement {
    var placed: CGAffineTransform { SlideRenderer.transform(self, in: rect) }
    /// Point of the outline (unit space) on the slide.
    func onSlide(_ x: Double, _ y: Double) -> CGPoint { CGPoint(x: frame.x + x * frame.width, y: frame.y + y * frame.height).applying(placed) }
    func inOutline(_ p: CGPoint) -> CGPoint { let q = p.applying(placed.inverted()); return CGPoint(x: (q.x - frame.x) / max(frame.width, 0.001), y: (q.y - frame.y) / max(frame.height, 0.001)) }
    /// An open path with two points: a plain line, handled by its ends.
    var isLine: Bool { shape == .custom && !isPathClosed && path.count == 2 && !path.contains(where: \.isCurved) }
    mutating func setLine(_ a: CGPoint, _ b: CGPoint) {
        let w = max(1, abs(b.x - a.x)), h = max(1, abs(b.y - a.y)), x = abs(b.x - a.x) < 1 ? a.x - 0.5 : min(a.x, b.x), y = abs(b.y - a.y) < 1 ? a.y - 0.5 : min(a.y, b.y)
        rotation = 0; flippedHorizontally = false; flippedVertically = false; frame = ProRect(x, y, w, h)
        setPath([a, b].map { ProPathPoint(($0.x - x) / w, ($0.y - y) / h) }, closed: false)
    }
    /// Replaces the outline and fits the box around it, keeping every point where it is on the slide.
    mutating func reshape(_ pts: [ProPathPoint], closed: Bool) {
        let old = rect, t = placed, box = SlideRenderer.path(pts, closed: closed, in: old).boundingBoxOfPath
        guard !box.isNull else { return }
        let w = max(1, box.width), h = max(1, box.height), c = CGPoint(x: box.minX + box.width / 2, y: box.minY + box.height / 2).applying(t)
        frame = ProRect(c.x - w / 2, c.y - h / 2, w, h)
        let x0 = box.midX - w / 2, y0 = box.midY - h / 2
        setPath(pts.map { $0.map { ((old.minX + $0 * old.width - x0) / w, (old.minY + $1 * old.height - y0) / h) } }, closed: closed)
    }
    /// Whether a click at `p` (slide coordinates) means this object.
    func covers(_ p: CGPoint, tolerance: Double) -> Bool {
        let q = p.applying(placed.inverted())
        if isTextBox || fillMedia != nil { return rect.insetBy(dx: -tolerance / 2, dy: -tolerance / 2).contains(q) }
        let path = SlideRenderer.path(self, in: rect)
        if isPathClosed, path.contains(q) { return true }
        return path.copy(strokingWithWidth: max(strokeEnabled ? strokeWidth : 0, tolerance * 2), lineCap: .butt, lineJoin: .miter, miterLimit: 4).contains(q)
    }
}
