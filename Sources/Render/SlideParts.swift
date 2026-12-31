import AppKit
import Core
import ProFormat

/// A slide cut into the pieces that can change on their own. Everything that never changes shares one picture;
/// live text, conditions, builds and scrolling text get their own, so a running timer redraws only itself.
struct SlidePlan: Sendable {
    struct Part: Sendable {
        enum Kind: Sendable { case still, live, ticker }
        var kind: Kind
        var elements: [ProElement]
        /// Where it sits on the canvas, measured from the top left.
        var region: CGRect
        /// Set when the piece is a single object that appears, disappears or changes by itself.
        var element: String?
    }
    let slide: ProSlide
    let canvas: CGSize
    let background: ProColor?
    let parts: [Part]
    let builds: BuildSchedule

    init(_ slide: ProSlide) {
        self.slide = slide
        canvas = CGSize(width: max(1, slide.size.width), height: max(1, slide.size.height))
        background = slide.drawsBackground ? slide.background : nil
        builds = BuildSchedule(slide)
        var parts: [Part] = []
        for e in slide.elements {
            let links = e.raw.messages(6), scrolls = e.scroller.isEnabled && e.rtf != nil
            guard !e.isHidden, e.opacity > 0 else { continue }
            let live = !links.isEmpty, own = live || builds.has(e.id)
            var body = e
            if scrolls { body.rtf = nil }
            if !scrolls || e.fillEnabled || e.strokeEnabled {
                let r = Self.region(body, canvas)
                if !r.isEmpty {
                    if !own, !scrolls, let last = parts.indices.last, parts[last].kind == .still, parts[last].element == nil {
                        parts[last].elements.append(body); parts[last].region = parts[last].region.union(r)
                    } else { parts.append(Part(kind: live && !scrolls ? .live : .still, elements: [body], region: r, element: own || scrolls ? e.id : nil)) }
                }
            }
            if scrolls { parts.append(Part(kind: .ticker, elements: [e], region: CGRect(e.frame), element: e.id)) }
        }
        self.parts = parts
    }
    /// The area an element may paint: its turned frame, plus room for outline and shadow, cut to the canvas.
    static func region(_ e: ProElement, _ canvas: CGSize) -> CGRect {
        let all = CGRect(origin: .zero, size: canvas)
        var f = CGRect(e.frame)
        // A drawn outline may reach past its box, for example a mask with an opening.
        if case .custom = e.shape { for p in e.path where p.x < 0 || p.x > 1 || p.y < 0 || p.y > 1 { f = f.union(CGRect(x: e.frame.x + p.x * e.frame.width, y: e.frame.y + p.y * e.frame.height, width: 0, height: 0)) } }
        if e.textScaling == .container { f.size.height = max(f.height, canvas.height - f.minY) } // the box grows with its text
        if e.rotation != 0 {
            let c = CGPoint(x: f.midX, y: f.midY)
            f = f.applying(CGAffineTransform(translationX: c.x, y: c.y).rotated(by: e.rotation * .pi / 180).translatedBy(x: -c.x, y: -c.y))
        }
        var margin = 24.0
        if e.strokeEnabled { margin += e.strokeWidth }
        if e.shadowEnabled { margin += e.shadow.offset + e.shadow.blur * 2 }
        if e.textShadowEnabled { margin += e.textShadow.offset + e.textShadow.blur * 2 }
        if e.feather.isEnabled { margin += e.feather.radius * max(f.width, f.height) }
        if e.lineBackground.isEnabled { let b = e.lineBackground; margin += 200 + abs(b.addedWidth) + abs(b.addedHeight) + abs(b.shiftX) + abs(b.shiftY) }
        return f.insetBy(dx: -margin, dy: -margin).intersection(all).nonNull
    }
}
extension CGRect {
    init(_ r: ProRect) { self.init(x: r.x, y: r.y, width: max(0, r.width), height: max(0, r.height)) }
    var nonNull: CGRect { isNull ? .zero : self }
}

/// What an element shows at this moment. Two equal values draw the same picture.
struct LiveContent: Equatable, @unchecked Sendable {
    var text: NSAttributedString?
    var fill: ProColor?
    /// The slide to draw inside the element, for "picture of the current or next slide".
    var slide: ProSlide?
    var isVisible = true
}

/// Everything a background thread needs to draw one part.
struct PartJob: @unchecked Sendable {
    var part: SlidePlan.Part, slide: ProSlide, canvas: CGSize
    /// Pixels per canvas unit.
    var scale: Double
    var live: LiveContent
    /// Where media files really are; looked up beforehand because that belongs to the main thread.
    var files: [URL: URL]

    struct Picture: @unchecked Sendable { var image: CGImage; var frame: CGRect }

    /// Whole pixels, so text is not blurred by a shift of half a pixel.
    var pixels: CGRect { CGRect(x: part.region.minX * scale, y: part.region.minY * scale, width: part.region.width * scale, height: part.region.height * scale).integral }

    /// A file replaced by another one under its name is drawn again.
    private var stamps: [FileStamp?] { (part.elements + (live.slide?.elements ?? [])).compactMap(\.fillMedia?.url).map { FileStamp(files[$0] ?? $0) } }

    func draw() -> Picture? {
        let px = pixels
        guard scale > 0, px.width >= 1, px.height >= 1 else { return nil }
        let frame = CGRect(x: px.minX / scale, y: px.minY / scale, width: px.width / scale, height: px.height / scale)
        let key = RenderCache.Key(elements: part.elements.map { $0.raw.encoded() }, pixels: px, scale: scale, text: live.text, fill: live.fill, inner: live.slide?.raw.encoded(), files: files, stamps: stamps)
        if let hit = RenderCache.shared[key] { return Picture(image: hit, frame: frame) }
        guard let ctx = Self.context(px.size) else { return nil }
        let full = CGSize(width: canvas.width * scale, height: canvas.height * scale)
        ctx.translateBy(x: -px.minX, y: px.maxY - full.height)
        var one = slide
        one.elements = part.elements.map { e in
            guard let c = live.fill else { return e }
            var e = e; e.fillColor = ProColor(c.r, c.g, c.b, e.fillColor?.a ?? c.a); return e
        }
        renderer.draw(one, in: ctx, size: full)
        if let s = live.slide, let e = part.elements.first { // a slide inside a slide
            let f = e.frame, k = min(f.width / max(s.size.width, 1), f.height / max(s.size.height, 1)) * scale
            let w = s.size.width * k, h = s.size.height * k
            ctx.saveGState()
            ctx.translateBy(x: f.x * scale + (f.width * scale - w) / 2, y: full.height - (f.y + f.height) * scale + (f.height * scale - h) / 2)
            ctx.clip(to: CGRect(x: 0, y: 0, width: w, height: h))
            renderer.draw(s, in: ctx, size: CGSize(width: w, height: h))
            ctx.restoreGState()
        }
        guard let img = ctx.makeImage() else { return nil }
        RenderCache.shared[key] = img
        return Picture(image: img, frame: frame)
    }
    private var renderer: SlideRenderer {
        var r = SlideRenderer()
        r.drawsBackground = false
        r.isVisible = { !$0.isHidden }
        if let t = live.text { let id = part.element; r.liveText = { $0.id == id ? t : nil } }
        r.image = { [files] m in m.url.flatMap { ImageCache.shared.image(files[$0] ?? $0, from: m.start) } }
        return r
    }
    /// The pixel layout Core Animation shows without converting it.
    static func context(_ size: CGSize) -> CGContext? {
        CGContext(data: nil, width: max(1, Int(size.width)), height: max(1, Int(size.height)), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!,
                  bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
    }
}

/// Pictures drawn recently. Two outputs of one screen share them, and the next slide is drawn ahead of time.
final class RenderCache: @unchecked Sendable {
    static let shared = RenderCache()
    struct Key: Hashable {
        var elements: [Data], pixels: CGRect, scale: Double, text: NSAttributedString?, fill: ProColor?, inner: Data?, files: [URL: URL], stamps: [FileStamp?]
        func hash(into h: inout Hasher) {
            // Data hashes only its first bytes, so add the length and the end, where slides differ.
            for e in elements { h.combine(e.count); h.combine(e.suffix(64)) }
            h.combine(pixels.width); h.combine(pixels.height); h.combine(scale); h.combine(text?.string)
        }
    }
    private final class Box: NSObject {
        let key: Key
        init(_ k: Key) { key = k }
        override var hash: Int { key.hashValue }
        override func isEqual(_ o: Any?) -> Bool { (o as? Box)?.key == key }
    }
    private let cache = NSCache<Box, CGImage>()
    init() { cache.totalCostLimit = 160 << 20 }
    subscript(_ k: Key) -> CGImage? {
        get { cache.object(forKey: Box(k)) }
        set { if let newValue { cache.setObject(newValue, forKey: Box(k), cost: newValue.bytesPerRow * newValue.height) } }
    }
    func removeAll() { cache.removeAllObjects() }
}

/// How long drawing takes, for the settings page and tests.
public final class RenderStatistics: @unchecked Sendable {
    public static let shared = RenderStatistics()
    private let lock = NSLock()
    private var draws: [Double] = [], commits: [Double] = []
    private func add(_ v: Double, to list: ReferenceWritableKeyPath<RenderStatistics, [Double]>) { lock.withLock { self[keyPath: list].append(v); if self[keyPath: list].count > 240 { self[keyPath: list].removeFirst(120) } } }
    func drew(_ seconds: Double) { add(seconds, to: \.draws) }
    func blocked(_ seconds: Double) { add(seconds, to: \.commits) }
    /// Milliseconds: drawing in the background, and work on the main thread, which has to stay below one frame.
    public var summary: (lastDraw: Double, slowestDraw: Double, slowestMain: Double, count: Int) {
        lock.withLock { ((draws.last ?? 0) * 1000, (draws.max() ?? 0) * 1000, (commits.max() ?? 0) * 1000, draws.count) }
    }
    public func reset() { lock.withLock { draws = []; commits = [] } }
}

enum RenderQueue {
    private static let queue = DispatchQueue(label: "app.amvon.render", qos: .userInteractive, attributes: .concurrent)
    private static let ahead = DispatchQueue(label: "app.amvon.render.ahead", qos: .utility)
    /// Draws all jobs and hands the pictures over on the main thread, or right away when `sync` is set.
    @MainActor static func run(_ jobs: [PartJob], sync: Bool, done: @escaping @MainActor ([PartJob.Picture?]) -> Void) {
        if sync || jobs.isEmpty { done(jobs.map(timed)); return }
        queue.async {
            let out = Results(jobs.count)
            DispatchQueue.concurrentPerform(iterations: jobs.count) { i in out.set(i, timed(jobs[i])) }
            DispatchQueue.main.async { MainActor.assumeIsolated { done(out.items) } }
        }
    }
    static func prepare(_ jobs: [PartJob]) { ahead.async { jobs.forEach { _ = $0.draw() } } }
    @Sendable private static func timed(_ j: PartJob) -> PartJob.Picture? {
        let t = CACurrentMediaTime(); defer { RenderStatistics.shared.drew(CACurrentMediaTime() - t) }
        return j.draw()
    }
    private final class Results: @unchecked Sendable {
        var items: [PartJob.Picture?]; let lock = NSLock()
        init(_ n: Int) { items = Array(repeating: nil, count: n) }
        func set(_ i: Int, _ p: PartJob.Picture?) { lock.withLock { items[i] = p } }
    }
}
