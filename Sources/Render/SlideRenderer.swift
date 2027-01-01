import Accelerate
import AppKit
import AVFoundation
import Core
import ProFormat
import UniformTypeIdentifiers

/// Draws slides into bitmaps. Used by thumbnails, previews, outputs, exports and tests alike, so they always agree.
public struct SlideRenderer {
    /// Live text for an element, or nil to use what is stored.
    public var liveText: (ProElement) -> NSAttributedString? = { _ in nil }
    public var isVisible: (ProElement) -> Bool = { !$0.isHidden }
    public var image: (ProMedia) -> CGImage? = { ImageCache.shared.image($0.url, from: $0.start) }
    public var drawsBackground = true
    /// Leaves out an object's words, for example while they are being typed in place.
    public var hidesText: (ProElement) -> Bool = { _ in false }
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
        for e in slide.elements where isVisible(e) { draw(e, in: ctx, scale: k, canvas: canvas) }
    }
    private func draw(_ e: ProElement, in ctx: CGContext, scale k: Double, canvas: ProSize) {
        guard e.opacity > 0 else { return }
        let layout = e.rtf == nil ? nil : TextLayout(e, override: liveText(e))
        let f = layout?.frame ?? CGRect(x: e.frame.x, y: e.frame.y, width: e.frame.width, height: e.frame.height)
        guard f.width.isFinite, f.height.isFinite, f.width < 1e6, f.height < 1e6 else { return }
        ctx.saveGState(); defer { ctx.restoreGState() }
        ctx.concatenate(Self.transform(e, in: f))
        let cutsOut = layout.map { $0.text.length > 0 && $0.text.attribute(.proFill, at: 0, effectiveRange: nil) as? ProTextFill == .cutOut } ?? false
        if e.opacity < 1 || cutsOut { ctx.setAlpha(min(1, e.opacity)); ctx.beginTransparencyLayer(auxiliaryInfo: nil) }
        defer { if e.opacity < 1 || cutsOut { ctx.endTransparencyLayer() } }
        drawShape(e, f, layout, ctx, k)
        if let layout, layout.text.length > 0, !hidesText(e) { drawText(e, layout, ctx, k, canvas) }
    }
    /// Rotation and mirroring of an object around its middle, in slide coordinates.
    public static func transform(_ e: ProElement, in f: CGRect) -> CGAffineTransform {
        guard e.rotation != 0 || e.flippedHorizontally || e.flippedVertically else { return .identity }
        return CGAffineTransform(translationX: f.midX, y: f.midY).rotated(by: e.rotation * .pi / 180)
            .scaledBy(x: e.flippedHorizontally ? -1 : 1, y: e.flippedVertically ? -1 : 1).translatedBy(x: -f.midX, y: -f.midY)
    }
    /// Runs `body` as one picture that throws a single shadow.
    private func shadowed(_ s: ProShadow?, _ ctx: CGContext, _ k: Double, _ body: () -> Void) {
        guard let s else { body(); return }
        let a = s.angle * .pi / 180
        ctx.saveGState()
        ctx.setShadow(offset: CGSize(width: cos(a) * s.offset * k, height: sin(a) * s.offset * k), blur: s.blur * k, color: s.color.ns.withAlphaComponent(s.opacity).cgColor)
        ctx.beginTransparencyLayer(auxiliaryInfo: nil); body(); ctx.endTransparencyLayer()
        ctx.restoreGState()
    }

    // MARK: Shape
    private func drawShape(_ e: ProElement, _ f: CGRect, _ layout: TextLayout?, _ ctx: CGContext, _ k: Double) {
        let fills = e.fillEnabled, strokes = e.strokeEnabled && e.strokeWidth > 0
        guard fills || strokes else { return }
        let lines = e.lineBackground
        let path = lines.isEnabled ? Self.linePath(lines, layout, f) : Self.path(e, in: f)
        guard !path.isEmpty else { return }
        shadowed(e.shadowEnabled ? e.shadow : nil, ctx, k) {
            ctx.saveGState(); defer { ctx.restoreGState() }
            var area = path, box = lines.isEnabled ? path.boundingBox : f
            let feather = e.feather
            if feather.isEnabled, feather.radius > 0, let (mask, r) = Self.featherMask(feather, path, box, k) { ctx.clip(to: r, mask: mask); if feather.style != .inside { area = CGPath(rect: r, transform: nil); box = r } }
            if fills {
                if let g = e.fillGradient { ctx.saveGState(); ctx.addPath(area); ctx.clip(); Self.drawGradient(g, box, ctx); ctx.restoreGState() }
                else if let m = e.fillMedia { if let img = image(m) { ctx.saveGState(); ctx.addPath(area); ctx.clip(); Self.drawImage(img, m, f, ctx); ctx.restoreGState() } }
                else if let c = e.fillColor { ctx.addPath(area); ctx.setFillColor(c.cg); ctx.fillPath() }
            }
            if strokes {
                ctx.addPath(path); ctx.setStrokeColor(e.strokeColor.cg); ctx.setLineWidth(e.strokeWidth); ctx.setLineJoin(.miter)
                let dashes = e.strokeDashes; if !dashes.isEmpty { ctx.setLineDash(phase: 0, lengths: dashes.map { CGFloat($0) }) }
                ctx.strokePath()
            }
        }
    }
    /// An object's outline inside `f`, in slide coordinates.
    public static func path(_ e: ProElement, in f: CGRect) -> CGPath {
        let shape = e.shape
        var pts = e.path
        if case .rounded = shape { pts = shape.points(width: f.width, height: f.height) ?? pts }
        guard pts.count > 1 else { return shape == .ellipse ? CGPath(ellipseIn: f, transform: nil) : CGPath(rect: f, transform: nil) }
        return path(pts, closed: e.isPathClosed, in: f)
    }
    public static func path(_ pts: [ProPathPoint], closed: Bool, in f: CGRect) -> CGPath {
        func p(_ x: Double, _ y: Double) -> CGPoint { CGPoint(x: f.minX + x * f.width, y: f.minY + y * f.height) }
        let m = CGMutablePath()
        guard let first = pts.first else { return m }
        m.move(to: p(first.x, first.y))
        for i in 1..<max(2, pts.count + (closed ? 1 : 0)) where pts.count > 1 {
            let a = pts[i - 1], b = pts[i % pts.count]
            if a.outX == a.x, a.outY == a.y, b.inX == b.x, b.inY == b.y { m.addLine(to: p(b.x, b.y)) } else { m.addCurve(to: p(b.x, b.y), control1: p(a.outX, a.outY), control2: p(b.inX, b.inY)) }
        }
        if closed { m.closeSubpath() }
        return m
    }
    private static func linePath(_ b: ProLineBackground, _ layout: TextLayout?, _ f: CGRect) -> CGPath {
        let m = CGMutablePath(); guard let layout else { return m }
        var rows = layout.lines()
        let all = rows.reduce(CGRect.null) { $0.union($1) }
        if b.style == .fullWidth { rows = rows.map { CGRect(x: f.minX, y: $0.minY, width: f.width, height: $0.height) } }
        if b.style == .longestLine { rows = rows.map { CGRect(x: all.minX, y: $0.minY, width: all.width, height: $0.height) } }
        for r in rows { m.addRect(r.insetBy(dx: -b.addedWidth / 2, dy: -b.addedHeight / 2).offsetBy(dx: b.shiftX, dy: b.shiftY)) }
        return m
    }
    /// The outline as a soft grey picture, and where it goes.
    private static func featherMask(_ s: ProFeather, _ path: CGPath, _ box: CGRect, _ k: Double) -> (CGImage, CGRect)? {
        let soft = min(1, s.radius) * min(box.width, box.height) / 2
        guard soft * k > 0.5 else { return nil }
        let r = s.style == .inside ? box : box.insetBy(dx: -soft - 1, dy: -soft - 1), q = min(k, 2048 / max(r.width, r.height)) // blurred edges need no more detail
        let w = max(1, Int((r.width * q).rounded())), h = max(1, Int((r.height * q).rounded()))
        guard let c = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        c.scaleBy(x: Double(w) / r.width, y: Double(h) / r.height); c.translateBy(x: -r.minX, y: -r.minY)
        c.setFillColor(gray: 1, alpha: 1); c.addPath(path); c.fillPath()
        if s.style != .center { c.setStrokeColor(gray: s.style == .inside ? 0 : 1, alpha: 1); c.setLineWidth(soft); c.addPath(path); c.strokePath() }
        guard let data = c.data else { return nil }
        var kernel = UInt32(max(3, min(Double(min(w, h)), (soft * q).rounded()))); kernel |= 1
        var out = [UInt8](repeating: 0, count: w * h)
        let ok = out.withUnsafeMutableBytes { o -> Bool in
            var from = vImage_Buffer(data: data, height: vImagePixelCount(h), width: vImagePixelCount(w), rowBytes: c.bytesPerRow), to = vImage_Buffer(data: o.baseAddress, height: vImagePixelCount(h), width: vImagePixelCount(w), rowBytes: w)
            return vImageTentConvolve_Planar8(&from, &to, nil, 0, 0, kernel, kernel, 0, vImage_Flags(s.style == .inside ? kvImageBackgroundColorFill : kvImageEdgeExtend)) == kvImageNoError
        }
        guard ok, let p = CGDataProvider(data: Data(out) as CFData), let img = CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 8, bytesPerRow: w, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: [], provider: p, decode: nil, shouldInterpolate: true, intent: .defaultIntent) else { return nil }
        return (img, r)
    }
    /// Fills the clipped area. `f` is what the gradient spans.
    static func drawGradient(_ g: ProGradient, _ f: CGRect, _ ctx: CGContext) {
        let stops = g.stops.sorted { $0.position < $1.position }
        guard let last = stops.last else { return }
        // The blend point moves the middle colour between two stops.
        var colors: [CGColor] = [], places: [CGFloat] = []
        for (i, s) in stops.enumerated() {
            colors.append(s.color.cg); places.append(s.position)
            if i + 1 < stops.count, abs(s.blend - 0.5) > 0.001 {
                let n = stops[i + 1]; func mid(_ a: Double, _ b: Double) -> Double { (a + b) / 2 }
                colors.append(ProColor(mid(s.color.r, n.color.r), mid(s.color.g, n.color.g), mid(s.color.b, n.color.b), mid(s.color.a, n.color.a)).cg); places.append(s.position + (n.position - s.position) * min(1, max(0, s.blend)))
            }
        }
        if colors.count == 1 { colors.append(last.color.cg); places.append(1) }
        guard let grad = CGGradient(colorsSpace: CGColorSpace(name: CGColorSpace.sRGB), colors: colors as CFArray, locations: places) else { return }
        let c = CGPoint(x: f.midX, y: f.midY), all: CGGradientDrawingOptions = [.drawsBeforeStartLocation, .drawsAfterEndLocation], a = g.angle * .pi / 180, length = g.length > 0 ? g.length : 1
        switch g.kind {
        case .radial: ctx.drawRadialGradient(grad, startCenter: c, startRadius: 0, endCenter: c, endRadius: hypot(f.width, f.height) / 2 * length, options: all)
        case .angle: CGContextDrawConicGradient(ctx, grad, c, -a)
        case .linear:
            let d = (abs(cos(a)) * f.width + abs(sin(a)) * f.height) / 2 * length
            ctx.drawLinearGradient(grad, start: CGPoint(x: c.x - cos(a) * d, y: c.y + sin(a) * d), end: CGPoint(x: c.x + cos(a) * d, y: c.y - sin(a) * d), options: all)
        }
    }
    /// Places a picture in `f` the way its settings ask: fit, fill or stretch, alignment, crop, turns and mirroring.
    static func drawImage(_ source: CGImage, _ m: ProMedia, _ f: CGRect, _ ctx: CGContext) {
        var img = source
        if let c = m.crop, c.left + c.right < 1, c.top + c.bottom < 1 {
            let w = Double(img.width), h = Double(img.height)
            img = img.cropping(to: CGRect(x: c.left * w, y: c.top * h, width: (1 - c.left - c.right) * w, height: (1 - c.top - c.bottom) * h).integral) ?? img
        }
        let turned = m.turns == 90 || m.turns == 270, iw = Double(turned ? img.height : img.width), ih = Double(turned ? img.width : img.height)
        func put(_ img: CGImage, _ s: ProMedia.Scaling, _ align: Int) {
            var r = f
            if s != .stretch {
                let k = s == .fill ? max(f.width / iw, f.height / ih) : min(f.width / iw, f.height / ih), w = iw * k, h = ih * k
                let x = [1, 7, 8].contains(align) ? f.minX : [3, 4, 5].contains(align) ? f.maxX - w : f.midX - w / 2, y = (1...3).contains(align) ? f.minY : (5...7).contains(align) ? f.maxY - h : f.midY - h / 2
                r = CGRect(x: x, y: y, width: w, height: h)
            }
            ctx.saveGState(); ctx.translateBy(x: r.midX, y: r.midY); ctx.rotate(by: Double(m.turns) * .pi / 180)
            ctx.scaleBy(x: m.flippedHorizontally ? -1 : 1, y: m.flippedVertically ? 1 : -1)
            let w = turned ? r.height : r.width, h = turned ? r.width : r.height
            ctx.interpolationQuality = .high; ctx.draw(img, in: CGRect(x: -w / 2, y: -h / 2, width: w, height: h)); ctx.restoreGState()
        }
        if m.blursEdges, m.scaling == .fit, let small = tiny(img) { ctx.saveGState(); ctx.clip(to: f); put(small, .fill, 0); ctx.restoreGState() }
        put(img, m.scaling, m.alignment)
    }
    /// A picture reduced to a few pixels: drawn large it is a smooth blur.
    private static func tiny(_ img: CGImage) -> CGImage? {
        let k = 24 / Double(max(img.width, img.height, 1))
        guard let c = CGContext(data: nil, width: max(2, Int(Double(img.width) * k)), height: max(2, Int(Double(img.height) * k)), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        c.interpolationQuality = .high; c.draw(img, in: CGRect(x: 0, y: 0, width: c.width, height: c.height))
        return c.makeImage()
    }

    // MARK: Text
    private func drawText(_ e: ProElement, _ l: TextLayout, _ ctx: CGContext, _ k: Double, _ canvas: ProSize) {
        ctx.saveGState(); defer { ctx.restoreGState() }
        // Words that do not fit are cut at the top and bottom of the box; scrolled ones at its sides as well.
        if e.scroller.isEnabled { ctx.clip(to: l.frame) } else if l.height > l.area.height + 1 { ctx.clip(to: l.frame.insetBy(dx: -200, dy: 0)) }
        let place = CGRect(x: l.area.minX, y: l.top, width: l.area.width, height: max(l.height, l.area.height) + 2)
        func put(_ s: NSAttributedString) {
            NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: true)
            s.draw(with: place, options: [.usesLineFragmentOrigin, .usesFontLeading])
            NSGraphicsContext.restoreGraphicsState()
        }
        let shadow = e.textShadowEnabled ? e.textShadow : nil
        var fills: [(NSRange, ProTextFill)] = []
        l.text.enumerateAttribute(.proFill, in: l.text.fullRange) { v, r, _ in if let v = v as? ProTextFill { if case .other = v {} else { fills.append((r, v)) } } }
        guard !fills.isEmpty else { shadowed(shadow, ctx, k) { put(l.text) }; return }

        /// The text with only some letters visible, in white, to be used as a stencil.
        func stencil(_ keep: ProTextFill) -> NSAttributedString {
            let m = NSMutableAttributedString(attributedString: l.text)
            for a in [NSAttributedString.Key.strokeWidth, .backgroundColor, .underlineColor, .strikethroughColor] { m.removeAttribute(a, range: m.fullRange) }
            m.addAttribute(.foregroundColor, value: NSColor.clear, range: m.fullRange)
            for (r, f) in fills where f == keep { m.addAttribute(.foregroundColor, value: NSColor.white, range: r) }
            return m
        }
        let rest = NSMutableAttributedString(attributedString: l.text) // ordinary letters and all outlines
        for (r, _) in fills { rest.addAttribute(.foregroundColor, value: NSColor.clear, range: r) }
        shadowed(shadow, ctx, k) {
            for fill in Set(fills.map(\.1)) where fill != .cutOut {
                ctx.beginTransparencyLayer(auxiliaryInfo: nil)
                put(stencil(fill)); ctx.setBlendMode(.sourceIn)
                switch fill {
                case .gradient(let g, let all):
                    let span = all ? CGRect(x: 0, y: 0, width: canvas.width, height: canvas.height) : l.lines().reduce(CGRect.null) { $0.union($1) }
                    if !span.isNull { Self.drawGradient(g, span, ctx) }
                case .media(let d):
                    if let m = (try? WireMessage(data: d)).map(ProMedia.init(raw:)), let img = image(m) { Self.drawImage(img, m, l.frame, ctx) }
                default: break
                }
                ctx.endTransparencyLayer()
            }
            put(rest)
        }
        if fills.contains(where: { $0.1 == .cutOut }) { ctx.setBlendMode(.destinationOut); put(stencil(.cutOut)) }
    }
}

public final class ImageCache: @unchecked Sendable {
    public static let shared = ImageCache(pixels: 3840, megabytes: 192)
    /// Small ones, for lists and grids.
    public static let small = ImageCache(pixels: 960, megabytes: 64)
    private struct Name: Hashable { let url: URL, start: Double }
    private final class Box: NSObject { let n: Name; init(_ n: Name) { self.n = n }; override var hash: Int { n.hashValue }; override func isEqual(_ o: Any?) -> Bool { (o as? Box)?.n == n } }
    private final class Kept { let image: CGImage, stamp: FileStamp; init(_ i: CGImage, _ s: FileStamp) { image = i; stamp = s } }
    private let cache = NSCache<Box, Kept>(), pixels: Int
    /// `pixels`: the longer side at most, which keeps large photos from exhausting memory.
    init(pixels: Int, megabytes: Int) { self.pixels = pixels; cache.totalCostLimit = megabytes << 20 }
    public func image(_ url: URL?) -> CGImage? { image(url, from: 0) }
    /// A picture, or a still of a video that begins `start` seconds into its file. A file replaced by another one is read again.
    public func image(_ url: URL?, from start: Double) -> CGImage? {
        guard let url, let stamp = FileStamp(url) else { return nil }
        let box = Box(Name(url: url, start: start))
        if let hit = cache.object(forKey: box), hit.stamp == stamp { return hit.image }
        guard let img = UTType(filenameExtension: url.pathExtension)?.conforms(to: .audiovisualContent) == true ? Self.still(url, from: start, pixels: min(pixels, 1920)) : picture(url) else { return nil }
        cache.setObject(Kept(img, stamp), forKey: box, cost: img.bytesPerRow * img.height)
        return img
    }
    private func picture(_ url: URL) -> CGImage? {
        CGImageSourceCreateWithURL(url as CFURL, nil).flatMap { CGImageSourceCreateThumbnailAtIndex($0, 0, [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceCreateThumbnailWithTransform: true, kCGImageSourceThumbnailMaxPixelSize: pixels] as CFDictionary) }
    }
    /// A picture from a video, a moment after its start because many begin black, and never from what is cut off before it. `pixels`: the longer side at most.
    public static func still(_ url: URL, from start: Double, pixels: Int) -> CGImage? {
        let g = AVAssetImageGenerator(asset: AVURLAsset(url: url))
        g.appliesPreferredTrackTransform = true; g.maximumSize = CGSize(width: pixels, height: pixels)
        final class Box: @unchecked Sendable { var image: CGImage? }
        func frame(_ t: Double, before: CMTime) -> CGImage? {
            g.requestedTimeToleranceBefore = before; g.requestedTimeToleranceAfter = .positiveInfinity
            let box = Box(), done = DispatchSemaphore(value: 0)
            g.generateCGImageAsynchronously(for: CMTime(seconds: t, preferredTimescale: 600)) { i, _, _ in box.image = i; done.signal() }
            _ = done.wait(timeout: .now() + 3)
            return box.image
        }
        if start <= 0 { return frame(1, before: .positiveInfinity) }
        return frame(start + 1, before: CMTime(seconds: 1, preferredTimescale: 600)) ?? frame(start, before: .zero)
    }
}
