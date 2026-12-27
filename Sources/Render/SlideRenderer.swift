import AppKit
import Core
import ProFormat

/// Draws slides into bitmaps. Used by thumbnails, previews, outputs, exports and tests alike, so they always agree.
public struct SlideRenderer {
    /// Live text for an element, or nil to use what is stored.
    public var liveText: (ProElement) -> NSAttributedString? = { _ in nil }
    public var isVisible: (ProElement) -> Bool = { !$0.isHidden }
    public var image: (ProMedia) -> CGImage? = { ImageCache.shared.image($0.url) }
    public var drawsBackground = true
    public init() {}

    public func image(_ slide: ProSlide, pixels: CGSize) -> CGImage? {
        guard let ctx = CGContext(data: nil, width: max(1, Int(pixels.width.rounded())), height: max(1, Int(pixels.height.rounded())), bitsPerComponent: 8, bytesPerRow: 0,
                                  space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        draw(slide, in: ctx, size: CGSize(width: ctx.width, height: ctx.height))
        return ctx.makeImage()
    }
    /// `ctx` must be a bitmap context with the origin at the bottom left.
    public func draw(_ slide: ProSlide, in ctx: CGContext, size: CGSize) {
        let canvas = slide.size
        guard canvas.width > 0, canvas.height > 0 else { return }
        ctx.saveGState(); defer { ctx.restoreGState() }
        if drawsBackground, slide.drawsBackground { ctx.setFillColor(slide.background.cg); ctx.fill(CGRect(origin: .zero, size: size)) }
        let k = min(size.width / canvas.width, size.height / canvas.height)
        ctx.translateBy(x: (size.width - canvas.width * k) / 2, y: size.height - (size.height - canvas.height * k) / 2)
        ctx.scaleBy(x: k, y: -k)
        for e in slide.elements where isVisible(e) { draw(e, in: ctx, scale: k) }
    }
    private func draw(_ e: ProElement, in ctx: CGContext, scale k: Double) {
        guard e.opacity > 0 else { return }
        var f = CGRect(x: e.frame.x, y: e.frame.y, width: e.frame.width, height: e.frame.height)
        ctx.saveGState(); defer { ctx.restoreGState() }
        if e.rotation != 0 {
            ctx.translateBy(x: f.midX, y: f.midY); ctx.rotate(by: e.rotation * .pi / 180); ctx.translateBy(x: -f.midX, y: -f.midY)
        }
        ctx.setAlpha(e.opacity)
        ctx.beginTransparencyLayer(auxiliaryInfo: nil); defer { ctx.endTransparencyLayer() }

        var text: NSAttributedString?
        if e.rtf != nil {
            let t = RichText.fitted(RichText.display(e, override: liveText(e)), size: ProSize(f.width, f.height), mode: e.textScaling)
            if e.textScaling == .container { f.size.height = max(f.height, RichText.height(t, width: f.width)) }
            text = t
        }
        let path = Self.path(e, in: f)
        func shadow(_ s: ProShadow) {
            let a = s.angle * .pi / 180
            ctx.setShadow(offset: CGSize(width: cos(a) * s.offset * k, height: sin(a) * s.offset * k), blur: s.blur * k, color: s.color.ns.withAlphaComponent(s.opacity).cgColor)
        }
        if e.fillEnabled {
            ctx.saveGState()
            if e.shadowEnabled { shadow(e.shadow) }
            if let c = e.fillColor { ctx.addPath(path); ctx.setFillColor(c.cg); ctx.fillPath() }
            else if let g = e.raw.at(1, 9, 2) { drawGradient(g, path, f, ctx) }
            else if let m = e.fillMedia, let img = image(m) { drawImage(img, path, f, ctx) }
            ctx.restoreGState()
        }
        if e.strokeEnabled, e.strokeWidth > 0 {
            ctx.saveGState(); ctx.addPath(path); ctx.setStrokeColor(e.strokeColor.cg); ctx.setLineWidth(e.strokeWidth)
            let w = e.strokeWidth
            switch e.raw.at(1, 10)?.int(1) ?? 0 { case 1: ctx.setLineDash(phase: 0, lengths: [w, w]); case 2: ctx.setLineDash(phase: 0, lengths: [w * 2, w]); case 3: ctx.setLineDash(phase: 0, lengths: [w * 5, w * 2]); default: break }
            ctx.strokePath(); ctx.restoreGState()
        }
        guard let text, text.length > 0 else { return }
        ctx.saveGState(); ctx.clip(to: f)
        let h = RichText.height(text, width: f.width)
        let y: Double = switch e.verticalAlignment { case .top: f.minY; case .middle: f.midY - h / 2; case .bottom: f.maxY - h }
        if e.textShadowEnabled { shadow(e.textShadow) }
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: true)
        text.draw(with: CGRect(x: f.minX, y: y, width: f.width, height: max(h, f.height) + 2), options: [.usesLineFragmentOrigin, .usesFontLeading])
        NSGraphicsContext.restoreGraphicsState()
        ctx.restoreGState()
    }
    static func path(_ e: ProElement, in f: CGRect) -> CGPath {
        let shape = e.raw.at(1, 8, 3)
        switch shape?.int(1) ?? 1 {
        case 2: return CGPath(ellipseIn: f, transform: nil)
        case 11:
            let r = min(f.width, f.height) / 2 * min(1, max(0, shape?.message(2)?.double(1) ?? 0.25))
            return CGPath(roundedRect: f, cornerWidth: r, cornerHeight: r, transform: nil)
        default:
            let pts = e.path
            guard pts.count > 1 else { return CGPath(rect: f, transform: nil) }
            func p(_ x: Double, _ y: Double) -> CGPoint { CGPoint(x: f.minX + x * f.width, y: f.minY + y * f.height) }
            let m = CGMutablePath(); m.move(to: p(pts[0].x, pts[0].y))
            for i in 1...pts.count {
                let a = pts[i - 1], b = pts[i % pts.count]
                if i == pts.count, !(e.raw.at(1, 8)?.bool(1) ?? true) { break }
                m.addCurve(to: p(b.x, b.y), control1: p(a.outX, a.outY), control2: p(b.inX, b.inY))
            }
            m.closeSubpath()
            return m
        }
    }
    private func drawGradient(_ g: WireMessage, _ path: CGPath, _ f: CGRect, _ ctx: CGContext) {
        let stops = g.messages(4).map { ($0.message(1).map { ProColor(raw: $0) } ?? .black, $0.double(2) ?? 0) }.sorted { $0.1 < $1.1 }
        guard let grad = CGGradient(colorsSpace: CGColorSpace(name: CGColorSpace.sRGB), colors: stops.map(\.0.cg) as CFArray, locations: stops.map { CGFloat($0.1) }) else { return }
        ctx.saveGState(); ctx.addPath(path); ctx.clip()
        let c = CGPoint(x: f.midX, y: f.midY), all: CGGradientDrawingOptions = [.drawsBeforeStartLocation, .drawsAfterEndLocation]
        if g.int(1) == 1 { ctx.drawRadialGradient(grad, startCenter: c, startRadius: 0, endCenter: c, endRadius: hypot(f.width, f.height) / 2, options: all) } else {
            let a = (g.double(2) ?? 0) * .pi / 180, d = (abs(cos(a)) * f.width + abs(sin(a)) * f.height) / 2
            ctx.drawLinearGradient(grad, start: CGPoint(x: c.x - cos(a) * d, y: c.y + sin(a) * d), end: CGPoint(x: c.x + cos(a) * d, y: c.y - sin(a) * d), options: all)
        }
        ctx.restoreGState()
    }
    private func drawImage(_ img: CGImage, _ path: CGPath, _ f: CGRect, _ ctx: CGContext) {
        ctx.saveGState(); ctx.addPath(path); ctx.clip()
        ctx.translateBy(x: f.minX, y: f.maxY); ctx.scaleBy(x: 1, y: -1)
        let k = min(f.width / Double(img.width), f.height / Double(img.height)), w = Double(img.width) * k, h = Double(img.height) * k
        ctx.draw(img, in: CGRect(x: (f.width - w) / 2, y: (f.height - h) / 2, width: w, height: h))
        ctx.restoreGState()
    }
}

public final class ImageCache: @unchecked Sendable {
    public static let shared = ImageCache()
    private let cache = NSCache<NSURL, CGImage>()
    init() { cache.totalCostLimit = 512 << 20 }
    /// Decodes at most 4K, which keeps large photos from exhausting memory.
    public func image(_ url: URL?) -> CGImage? {
        guard let url, url.isFileURL else { return nil }
        if let hit = cache.object(forKey: url as NSURL) { return hit }
        guard let src = CGImageSourceCreateWithURL(url as CFURL, nil),
              let img = CGImageSourceCreateThumbnailAtIndex(src, 0, [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceCreateThumbnailWithTransform: true, kCGImageSourceThumbnailMaxPixelSize: 3840] as CFDictionary) else { return nil }
        cache.setObject(img, forKey: url as NSURL, cost: img.bytesPerRow * img.height)
        return img
    }
}
