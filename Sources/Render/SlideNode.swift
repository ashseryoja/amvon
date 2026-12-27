import AppKit
import Core
import ProFormat

/// One slide on screen: a background, and a canvas in slide coordinates holding its parts.
@MainActor final class SlideNode: LayerNode {
    private let context: AppContext
    private var content: Content?
    private var scale = 1.0
    private var generation = 0
    /// What the content was made from; the compositor compares it to notice edits to a slide that is already on air.
    private(set) var source: ProSlide?
    private(set) var step = 0

    init(context: AppContext) { self.context = context; super.init() }
    override var isOpaque: Bool { (content?.plan.background?.a ?? 0) >= 1 }
    var plan: SlidePlan? { content?.plan }

    @MainActor private final class Content {
        let plan: SlidePlan
        let layer = CALayer(), back = CALayer(), canvas = CALayer()
        var parts: [Part] = []
        init(_ p: SlidePlan) {
            plan = p
            for l in [layer, back, canvas] { l.actions = noActions; l.anchorPoint = .zero }
            back.backgroundColor = p.background?.cg
            canvas.bounds = CGRect(origin: .zero, size: p.canvas); canvas.masksToBounds = true
            layer.sublayers = [back, canvas]
            parts = p.parts.map { Part($0) }
            canvas.sublayers = parts.map(\.layer)
        }
        /// Pixels per canvas unit for an output of this size.
        func pixelScale(_ size: CGSize, _ s: Double) -> Double { min(size.width / plan.canvas.width, size.height / plan.canvas.height) * s }
    }
    @MainActor private final class Part {
        /// `layer` has the position and leaves the slide; `body` has the picture and arrives. Apart, the two never disturb each other.
        let part: SlidePlan.Part, layer = CALayer(), body = CALayer(), ticker: TickerLayer?
        var live: LiveContent?, drawnScale = 0.0, isBuilt = true
        init(_ p: SlidePlan.Part) {
            part = p
            for l in [layer, body] { l.actions = noActions; l.anchorPoint = .zero }
            body.contentsGravity = .resize; layer.addSublayer(body)
            ticker = p.kind == .ticker ? TickerLayer() : nil
            if let t = ticker { body.addSublayer(t.layer) }
        }
        func updateVisibility() { layer.isHidden = !(live?.isVisible ?? true) }
    }

    // MARK: Drawing
    /// Draws `slide` and shows it once every part is ready, all in one frame. `ready` runs just before that.
    func show(_ slide: ProSlide, step: Int, live: LiveValues, sync: Bool, ready: @escaping @MainActor () -> Void = {}) {
        generation += 1
        let mine = generation, new = Content(SlidePlan(slide)), px = new.pixelScale(size, scale)
        source = slide
        let states = new.plan.parts.map { live.content(of: $0, in: slide) }
        let work = zip(new.plan.parts, states).map { Self.jobs($0, $1, plan: new.plan, scale: px, context: context) }
        RenderQueue.run(work.flatMap(\.jobs), sync: sync) { [weak self] pictures in
            guard let self, self.generation == mine else { return }
            let t = CACurrentMediaTime(); defer { RenderStatistics.shared.blocked(CACurrentMediaTime() - t) }
            CATransaction.begin(); CATransaction.setDisableActions(true); defer { CATransaction.commit() }
            var i = 0
            for (n, w) in work.enumerated() {
                let p = new.parts[n]
                p.live = states[n]
                self.place(Array(pictures[i..<i + w.jobs.count]), strip: w.strip, scale: px, in: p, of: new, restart: true)
                i += w.jobs.count
            }
            let fresh = self.content == nil
            self.content?.layer.removeFromSuperlayer()
            self.content = new
            self.inner.addSublayer(new.layer)
            self.arrange()
            self.step = step
            for p in new.parts { if let id = p.part.element { self.setBuilt(p, new.plan.builds.isShown(id, after: fresh && step == 0 ? -1 : step)) } }
            ready()
            if fresh, step == 0 { self.runBuilds(0) }
            // Sizes may have changed while drawing.
            if abs(new.pixelScale(self.size, self.scale) - px) > 0.001 { self.redraw(live: live, sync: false) }
        }
    }
    /// Redraws the parts whose live values changed, and nothing else.
    func update(live: LiveValues, sync: Bool) {
        guard let c = content, let s = source else { return }
        for p in c.parts where p.part.kind != .still || p.part.element != nil {
            let now = live.content(of: p.part, in: s)
            if now != p.live { draw(p, now, c, sync: sync, restart: false) }
        }
    }
    private func redraw(live: LiveValues, sync: Bool) {
        guard let c = content, let s = source else { return }
        for p in c.parts { draw(p, live.content(of: p.part, in: s), c, sync: sync, restart: false) }
    }
    private func draw(_ p: Part, _ now: LiveContent, _ c: Content, sync: Bool, restart: Bool) {
        p.live = now
        guard now.isVisible else { p.updateVisibility(); return }
        let px = c.pixelScale(size, scale), w = Self.jobs(p.part, now, plan: c.plan, scale: px, context: context)
        RenderQueue.run(w.jobs, sync: sync) { [weak self, weak p] pictures in
            guard let self, let p, self.content === c, p.live == now else { return } // a newer value is already on its way
            CATransaction.begin(); CATransaction.setDisableActions(true)
            self.place(pictures, strip: w.strip, scale: px, in: p, of: c, restart: restart)
            CATransaction.commit()
        }
    }
    private func place(_ pictures: [PartJob.Picture?], strip: CGSize, scale px: Double, in p: Part, of c: Content, restart: Bool) {
        p.updateVisibility()
        guard p.live?.isVisible ?? true else { return }
        p.drawnScale = px
        let h = c.plan.canvas.height
        if let t = p.ticker, let e = p.part.elements.first {
            let f = e.frame
            p.layer.bounds = CGRect(x: 0, y: 0, width: f.width, height: f.height)
            p.layer.position = CGPoint(x: f.x, y: h - f.y - f.height); p.body.bounds = p.layer.bounds
            t.layer.position = .zero
            if e.rotation != 0 {
                let a = -e.rotation * .pi / 180, m = CATransform3DTranslate(CATransform3DRotate(CATransform3DMakeTranslation(f.width / 2, f.height / 2, 0), a, 0, 0, 1), -f.width / 2, -f.height / 2, 0)
                t.layer.transform = m
            }
            t.layer.opacity = Float(e.opacity)
            t.show(pictures, strip: strip, of: e, canvas: c.plan.canvas, restart: restart)
        } else if let q = pictures.first ?? nil {
            p.body.contents = q.image
            p.layer.bounds = CGRect(origin: .zero, size: q.frame.size); p.body.bounds = p.layer.bounds
            p.layer.position = CGPoint(x: q.frame.minX, y: h - q.frame.maxY)
        } else { p.body.contents = nil }
    }
    static func jobs(_ part: SlidePlan.Part, _ live: LiveContent, plan: SlidePlan, scale: Double, context: AppContext) -> (jobs: [PartJob], strip: CGSize) {
        guard live.isVisible else { return ([], .zero) }
        var files: [URL: URL] = [:]
        for u in (part.elements + (live.slide?.elements ?? [])).compactMap(\.fillMedia?.url) { files[u] = context.resolve(u) }
        if part.kind == .ticker, let e = part.elements.first { return TickerLayer.jobs(e, live: live, scale: scale, files: files) }
        return ([PartJob(part: part, slide: plan.slide, canvas: plan.canvas, scale: scale, live: live, files: files)], .zero)
    }
    /// Draws a slide that is likely to come next, so that it appears without delay.
    static func prepare(_ slide: ProSlide, size: CGSize, scale: Double, live: LiveValues) {
        let c = SlidePlan(slide), px = min(size.width / c.canvas.width, size.height / c.canvas.height) * scale
        guard px > 0 else { return }
        RenderQueue.prepare(c.parts.filter { $0.kind == .still }.flatMap { jobs($0, live.content(of: $0, in: slide), plan: c, scale: px, context: live.context).jobs })
    }

    // MARK: Size
    override func resize(_ size: CGSize, scale: Double) {
        super.resize(size, scale: scale)
        self.scale = scale
        arrange()
    }
    /// Fits the canvas into the output on whole pixels. Pictures are stretched at once and redrawn sharp by `sharpen`.
    private func arrange() {
        guard let c = content, size.width > 0, size.height > 0 else { return }
        c.layer.bounds = CGRect(origin: .zero, size: size); c.back.bounds = c.layer.bounds
        let k = c.pixelScale(size, 1)
        c.canvas.transform = CATransform3DMakeScale(k, k, 1)
        func snap(_ v: Double) -> Double { (v * scale).rounded() / scale }
        c.canvas.position = CGPoint(x: snap((size.width - c.plan.canvas.width * k) / 2), y: snap((size.height - c.plan.canvas.height * k) / 2))
    }
    func sharpen(live: LiveValues, sync: Bool) {
        guard let c = content else { return }
        let px = c.pixelScale(size, scale)
        if c.parts.contains(where: { $0.live?.isVisible == true && abs($0.drawnScale - px) > 0.001 }) { redraw(live: live, sync: sync) }
    }

    // MARK: Builds
    private func setBuilt(_ p: Part, _ on: Bool) { if on { p.layer.removeAllAnimations(); p.layer.mask = nil }; p.isBuilt = on; p.layer.opacity = on ? 1 : 0 }
    private func runBuilds(_ step: Int) {
        guard let c = content else { return }
        for e in c.plan.builds.events where e.step == step {
            for p in c.parts where p.part.element == e.element {
                let was = p.isBuilt
                let own = p.layer.bounds.size
                if e.isIn { setBuilt(p, true) } else { p.isBuilt = false }
                if e.isIn, !was { LayerTransitions.enter(p.body, e.transition, size: own, travel: c.plan.canvas, after: e.begin) }
                else if !e.isIn, was { LayerTransitions.exit(p.layer, e.transition, size: own, travel: c.plan.canvas, after: e.begin) }
            }
        }
    }
    /// Runs the builds up to `new`, one click at a time; going back jumps without animation.
    func advance(to new: Int) {
        guard let c = content, new != step else { return }
        CATransaction.begin(); CATransaction.setDisableActions(true); defer { CATransaction.commit() }
        if new > step { for s in (step + 1)...new { runBuilds(s) } }
        else { for p in c.parts { if let id = p.part.element { p.layer.removeAllAnimations(); p.body.removeAllAnimations(); setBuilt(p, c.plan.builds.isShown(id, after: new)) } } }
        step = new
    }
}

/// A picture, video or camera. The layer comes from the media module; every output has its own.
@MainActor final class MediaNode: LayerNode {
    private let media: CALayer
    private let solid: Bool
    init(_ layer: CALayer, solid: Bool) { media = layer; self.solid = solid; super.init(); inner.addSublayer(layer) }
    override var isOpaque: Bool { solid }
    override func resize(_ size: CGSize, scale: Double) {
        super.resize(size, scale: scale)
        media.frame = CGRect(origin: .zero, size: size); media.contentsScale = scale
    }
}
