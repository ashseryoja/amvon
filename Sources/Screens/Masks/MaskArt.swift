import Foundation
import Core
import ProFormat
import Render

/// Building blocks of masks. A mask is a slide drawn over everything, usually black shapes.
enum MaskArt {
    enum Shape: String, CaseIterable, Identifiable { case rectangle, rounded, ellipse, triangle
        var id: String { rawValue }
        var title: String { switch self { case .rectangle: "Rectangle"; case .rounded: "Rounded rectangle"; case .ellipse: "Ellipse"; case .triangle: "Triangle" } }
        var symbol: String { switch self { case .rectangle: "rectangle"; case .rounded: "rectangle.roundedtop"; case .ellipse: "circle"; case .triangle: "triangle" } }
        var pro: ProShape { switch self { case .rectangle: .rectangle; case .rounded: .rounded(0.2); case .ellipse: .ellipse; case .triangle: .triangle } }
    }
    static func slide(_ m: MaskSpec) -> ProSlide { (try? WireMessage(data: m.slide)).map(ProSlide.init(raw:)) ?? ProSlide(size: ProSize(1920, 1080)) }
    static func empty(_ size: ProSize) -> ProSlide { var s = ProSlide(size: size); s.drawsBackground = false; return s }

    static func cover(_ shape: Shape, frame: ProRect) -> ProElement {
        var e = ProElement(name: shape.title, frame: frame)
        e.setShape(shape.pro); e.fillEnabled = true; e.fillColor = .black
        return e
    }
    static let opening = "Opening: "
    /// Black everywhere except inside the shape. The box of the object is the opening, so it moves and resizes like any other.
    static func opening(_ shape: Shape, frame: ProRect, canvas: ProSize) -> ProElement {
        var e = ProElement(name: opening + shape.title, frame: frame)
        e.fillEnabled = true; e.fillColor = .black
        fitOpening(&e, canvas: canvas)
        return e
    }
    static func openingShape(_ e: ProElement) -> Shape? { e.name.hasPrefix(opening) ? Shape.allCases.first { opening + $0.title == e.name } : nil }
    /// One line around the canvas and, against it, around the hole. It is worked out again after each resize.
    static func fitOpening(_ e: inout ProElement, canvas: ProSize) {
        guard let s = openingShape(e), let hole = s.pro.points(width: e.frame.width, height: e.frame.height), let first = hole.first else { return }
        let f = e.frame, w = max(f.width, 1), h = max(f.height, 1), far = 1.0 // a whole canvas of spare room on each side, for moving
        let x0 = (-far * canvas.width - f.x) / w, x1 = ((1 + far) * canvas.width - f.x) / w, y0 = (-far * canvas.height - f.y) / h, y1 = ((1 + far) * canvas.height - f.y) / h
        func p(_ x: Double, _ y: Double) -> ProPathPoint { ProPathPoint(x: x, y: y, inX: x, inY: y, outX: x, outY: y) }
        // Counterclockwise outside, clockwise inside: the middle stays empty. The bridge between them has no width.
        var ring = hole; ring[0].inX = first.x; ring[0].inY = first.y
        var end = first; end.outX = first.x; end.outY = first.y
        let gate = p(first.x, y0)
        e.setPath([gate, p(x0, y0), p(x0, y1), p(x1, y1), p(x1, y0), gate] + ring + [end], closed: true)
    }
    static func resize(_ e: inout ProElement, to f: ProRect, canvas: ProSize) { if openingShape(e) != nil { e.frame = f; fitOpening(&e, canvas: canvas) } else { e.setFrame(f) } }

    static func picture(_ url: URL, canvas: ProSize) -> ProElement? {
        guard let i = ImageCache.shared.image(url) else { return nil }
        let k = min(canvas.width / Double(i.width), canvas.height / Double(i.height)), w = Double(i.width) * k, h = Double(i.height) * k
        var e = ProElement(name: url.deletingPathExtension().lastPathComponent, frame: ProRect(((canvas.width - w) / 2).rounded(), ((canvas.height - h) / 2).rounded(), w.rounded(), h.rounded()))
        e.fillEnabled = true; e.fillMedia = ProMedia(url: url, content: .image, size: ProSize(Double(i.width), Double(i.height)))
        return e
    }
    static func starters(_ s: ProSize) -> [(String, () -> [ProElement])] {
        let w = s.width, h = s.height, side = min(w, h) * 0.9
        return [("Round opening", { [opening(.ellipse, frame: ProRect(((w - side) / 2).rounded(), ((h - side) / 2).rounded(), side.rounded(), side.rounded()), canvas: s)] }),
                ("Frame", { [opening(.rounded, frame: ProRect((w * 0.05).rounded(), (h * 0.05).rounded(), (w * 0.9).rounded(), (h * 0.9).rounded()), canvas: s)] }),
                ("Left half only", { [cover(.rectangle, frame: ProRect(w / 2, 0, w / 2, h))] }), ("Right half only", { [cover(.rectangle, frame: ProRect(0, 0, w / 2, h))] }),
                ("Wide picture, black bars", { let b = ((h - w / 2.39) / 2).rounded(); return b > 0 ? [cover(.rectangle, frame: ProRect(0, 0, w, b)), cover(.rectangle, frame: ProRect(0, h - b, w, b))] : [] })]
    }
}
