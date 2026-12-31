import ProFormat
import SwiftUI

/// Lines a box holds on to while it is moved over a slide: the slide's edges and centre, other boxes, guides. The same everywhere boxes are dragged.
public struct Snapping: Equatable, Sendable {
    /// Lines to hold on to, across and down, in points of the slide.
    public var x: [Double], y: [Double]
    public var grid: Double?
    /// `others`: boxes whose edges and centres count too.
    public init(size: ProSize, others: [CGRect] = [], grid: Double? = nil) {
        x = [0, size.width / 2, size.width] + others.flatMap { [$0.minX, $0.midX, $0.maxX] }; y = [0, size.height / 2, size.height] + others.flatMap { [$0.minY, $0.midY, $0.maxY] }; self.grid = grid
    }

    /// The shift that puts the nearest of `edges` on a line, and all the lines the box touches then: a box as wide as the slide touches both edges and the centre.
    public static func snap(_ edges: [Double], to lines: [Double], grid: Double? = nil, within d: Double) -> (shift: Double, lines: [Double]) {
        var best: Double?
        for e in edges { for t in lines where abs(t - e) <= d && abs(t - e) < abs(best ?? .infinity) { best = t - e } }
        if let best { return (best, touched(edges.map { $0 + best }, lines)) }
        if let grid, grid > 0, let e = edges.first { let t = (e / grid).rounded() * grid; if abs(t - e) <= max(d, grid / 2) { return (t - e, []) } }
        return (0, [])
    }
    /// The lines that run exactly through one of `edges`.
    public static func touched(_ edges: [Double], _ lines: [Double]) -> [Double] { Set(lines.filter { l in edges.contains { abs($0 - l) < 0.01 } }).sorted() }
}

/// What to draw over a canvas while something is dragged.
public struct SnapLines: Equatable, Sendable {
    public var x: [Double], y: [Double]
    public init(x: [Double] = [], y: [Double] = []) { self.x = x; self.y = y }
    public var isEmpty: Bool { x.isEmpty && y.isEmpty }
}
/// The lines a dragged box holds on to, and quietly the centre of the slide, so that one sees where it is.
public struct AlignmentLines: View {
    let size: ProSize, lines: SnapLines?
    /// `lines` nil: nothing is being dragged.
    public init(size: ProSize, lines: SnapLines?) { self.size = size; self.lines = lines }
    public var body: some View {
        if let lines {
            Canvas { g, room in
                let kx = room.width / max(size.width, 1), ky = room.height / max(size.height, 1)
                func draw(_ up: Bool, _ at: Double, _ style: StrokeStyle, _ c: Color) {
                    let v = up ? min(room.width - 0.5, max(0.5, at * kx)) : min(room.height - 0.5, max(0.5, at * ky))
                    g.stroke(Path { p in p.move(to: up ? CGPoint(x: v, y: 0) : CGPoint(x: 0, y: v)); p.addLine(to: up ? CGPoint(x: v, y: room.height) : CGPoint(x: room.width, y: v)) }, with: .color(c), style: style)
                }
                draw(true, size.width / 2, DS.guideDash, DS.guide.opacity(0.45)); draw(false, size.height / 2, DS.guideDash, DS.guide.opacity(0.45))
                for x in lines.x { draw(true, x, DS.guideLine, DS.guide) }; for y in lines.y { draw(false, y, DS.guideLine, DS.guide) }
            }.allowsHitTesting(false).accessibilityHidden(true)
        }
    }
}
public extension DS {
    /// Alignment lines over a slide. The one colour beside white: white is lost among words, outlines and light pictures.
    static let guide = Color(red: 0.32, green: 0.72, blue: 1)
    static let guideLine = StrokeStyle(lineWidth: 1), guideDash = StrokeStyle(lineWidth: 1, dash: [4, 4])
}

/// Where a drag leaves a box.
public enum BoxMath {
    /// The box that Tab goes to from another one; nil when it leaves the canvas.
    public static func next<ID: Equatable>(_ id: ID?, in ids: [ID], back: Bool) -> ID? {
        guard let id, let i = ids.firstIndex(of: id) else { return back ? ids.last : ids.first }
        let n = i + (back ? -1 : 1); return ids.indices.contains(n) ? ids[n] : nil
    }
    /// Moves a box; its edges and centre hold on to lines nearer than `snap`. Elsewhere it stays on whole points.
    public static func moved(_ f: ProRect, by d: CGSize, along s: Snapping, snap: Double) -> (frame: ProRect, lines: SnapLines) {
        func one(_ p: Double, _ len: Double, _ lines: [Double]) -> (Double, [Double]) {
            let r = Snapping.snap([p, p + len / 2, p + len], to: lines, within: snap); return r.lines.isEmpty ? (p.rounded(), []) : (p + r.shift, r.lines)
        }
        let x = snap > 0 ? one(f.x + d.width, f.width, s.x) : ((f.x + d.width).rounded(), []), y = snap > 0 ? one(f.y + d.height, f.height, s.y) : ((f.y + d.height).rounded(), [])
        return (ProRect(x.0, y.0, f.width, f.height), SnapLines(x: x.1, y: y.1))
    }
    /// Pulls one of eight handles, which run clockwise from the top left corner. The other side stays where it is, also when the box is turned.
    public static func resized(_ f: ProRect, handle n: Int, by d: CGSize, along s: Snapping, snap: Double, keepShape: Bool = false, turn: Double = 0) -> (frame: ProRect, lines: SnapLines) {
        let least = 10.0; var x0 = f.x, y0 = f.y, x1 = f.x + f.width, y1 = f.y + f.height, d = d, seen = SnapLines()
        if turn != 0 { let a = -turn * .pi / 180; d = CGSize(width: d.width * cos(a) - d.height * sin(a), height: d.width * sin(a) + d.height * cos(a)) }
        func stick(_ v: Double, _ lines: [Double]) -> Double { guard snap > 0, turn == 0 else { return v.rounded() }; let r = Snapping.snap([v], to: lines, within: snap); return r.lines.isEmpty ? v.rounded() : v + r.shift }
        let left = [0, 6, 7].contains(n), right = [2, 3, 4].contains(n), top = [0, 1, 2].contains(n), bottom = [4, 5, 6].contains(n)
        if left { x0 = min(stick(x0 + d.width, s.x), x1 - least) }; if right { x1 = max(stick(x1 + d.width, s.x), x0 + least) }
        if top { y0 = min(stick(y0 + d.height, s.y), y1 - least) }; if bottom { y1 = max(stick(y1 + d.height, s.y), y0 + least) }
        if keepShape, f.width > 0, f.height > 0, n % 2 == 0 {
            let k = max((x1 - x0) / f.width, (y1 - y0) / f.height), w = f.width * k, h = f.height * k
            if left { x0 = x1 - w } else { x1 = x0 + w }; if top { y0 = y1 - h } else { y1 = y0 + h }
        }
        if turn != 0 { // the centre moves along the turned sides
            let a = turn * .pi / 180, cx = f.x + f.width / 2, cy = f.y + f.height / 2, mx = (x0 + x1) / 2 - cx, my = (y0 + y1) / 2 - cy, w = x1 - x0, h = y1 - y0
            return (ProRect(cx + mx * cos(a) - my * sin(a) - w / 2, cy + mx * sin(a) + my * cos(a) - h / 2, w, h), seen)
        }
        if snap > 0 { seen = SnapLines(x: left || right ? Snapping.touched([left ? x0 : x1], s.x) : [], y: top || bottom ? Snapping.touched([top ? y0 : y1], s.y) : []) }
        return (ProRect(x0, y0, x1 - x0, y1 - y0), seen)
    }
}
