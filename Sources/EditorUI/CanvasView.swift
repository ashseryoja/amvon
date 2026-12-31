import AppKit
import Combine
import Core
import ProFormat
import Render
import SwiftUI

/// The slide being edited. Draws through `SlideRenderer`, so it looks exactly like the output; everything else is drawn over it.
final class CanvasView: NSView {
    let editor: SlideEditor
    let options: CanvasOptions
    /// View points per slide unit, and where the slide's corner is.
    private(set) var scale = 0.5
    private(set) var origin = CGPoint.zero
    private(set) var fits = true
    private var bag: Set<AnyCancellable> = []

    // One gesture at a time.
    enum Drag {
        case none, press(CGPoint, String?), marquee(CGPoint, Set<String>), pan(CGPoint, CGPoint)
        case move(CGPoint, ProSlide, CGRect), resize(Handle, CGPoint, ProSlide, CGRect, Double), rotate(ProSlide, CGPoint, Double)
        case end(Int, ProSlide), guide(String), pen, freehand([CGPoint]), point(Int, Int, ProSlide, String)
    }
    private(set) var drag = Drag.none
    private var marquee: CGRect?, readout: String?, pointer = CGPoint.zero
    /// The lines that what is being dragged is on, in points of the slide.
    private(set) var snapX: [Double] = [], snapY: [Double] = []
    private(set) var draft: [ProPathPoint] = []
    private(set) var activePoint: Int?
    private var picture: (slide: ProSlide, region: CGRect, size: CGSize, typing: String?, image: CGImage)?
    private var slowest = 0.0
    private let typingHost = TypingHost()
    private var ruler: Double { options.showsRulers ? 20 : 0 }

    init(_ e: SlideEditor, options: CanvasOptions) {
        editor = e; self.options = options
        super.init(frame: CGRect(x: 0, y: 0, width: 800, height: 500))
        wantsLayer = true; layerContentsRedrawPolicy = .onSetNeedsDisplay; clipsToBounds = true
        registerForDraggedTypes([.fileURL, .png, .tiff, NSPasteboard.PasteboardType(DragKind.mediaItem)])
        e.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] in self?.refresh() }.store(in: &bag)
        options.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] in self?.layoutSlide(); self?.refresh() }.store(in: &bag)
        e.zoomRequest.sink { [weak self] in self?.zoom(to: $0) }.store(in: &bag)
        setAccessibilityElement(true); setAccessibilityRole(.layoutArea); setAccessibilityLabel("Slide canvas")
    }
    required init?(coder: NSCoder) { fatalError("not used") }
    override var isFlipped: Bool { true }
    override var acceptsFirstResponder: Bool { true }
    override func acceptsFirstMouse(for e: NSEvent?) -> Bool { true }
    override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); EditorFocus.shared.placed(self, in: window); if let w = window { DispatchQueue.main.async { [weak self] in if let self, w.firstResponder === w { w.makeFirstResponder(self) } } } }

    func refresh() {
        if case .points(let id) = editor.tool, editor.slide.element(id) == nil { editor.tool = .select }
        if editor.tool != .pen, !draft.isEmpty { draft = [] }
        if case .points = editor.tool {} else { activePoint = nil }
        layoutSlide(); layoutTyping(); needsDisplay = true
    }

    // MARK: Place and zoom
    var slideSize: CGSize { CGSize(width: max(1, editor.slide.size.width), height: max(1, editor.slide.size.height)) }
    var slideRect: CGRect { CGRect(origin: origin, size: CGSize(width: slideSize.width * scale, height: slideSize.height * scale)) }
    func toSlide(_ p: CGPoint) -> CGPoint { CGPoint(x: (p.x - origin.x) / scale, y: (p.y - origin.y) / scale) }
    func toView(_ p: CGPoint) -> CGPoint { CGPoint(x: origin.x + p.x * scale, y: origin.y + p.y * scale) }
    private var placement: CGAffineTransform { CGAffineTransform(a: scale, b: 0, c: 0, d: scale, tx: origin.x, ty: origin.y) }
    override func layout() { super.layout(); layoutSlide(); layoutTyping() }
    override func setFrameSize(_ s: NSSize) { super.setFrameSize(s); layoutSlide(); layoutTyping(); needsDisplay = true }
    private func layoutSlide() {
        guard fits, bounds.width > 40, bounds.height > 40 else { return }
        let pad = 28.0, area = CGRect(x: ruler + pad, y: ruler + pad, width: bounds.width - ruler - 2 * pad, height: bounds.height - ruler - 2 * pad)
        let k = max(0.02, min(area.width / slideSize.width, area.height / slideSize.height))
        origin = CGPoint(x: (area.midX - slideSize.width * k / 2).rounded(), y: (area.midY - slideSize.height * k / 2).rounded())
        scale = k; editor.currentZoom = k
    }
    /// Nil fits the slide into the view.
    func zoom(to k: Double?, around p: CGPoint? = nil) {
        guard let k else { fits = true; layoutSlide(); refresh(); return }
        let p = p ?? CGPoint(x: bounds.midX, y: bounds.midY), at = toSlide(p)
        fits = false; scale = min(8, max(0.05, k)); origin = CGPoint(x: p.x - at.x * scale, y: p.y - at.y * scale)
        keepInSight(); editor.currentZoom = scale; refresh()
    }
    private func pan(_ d: CGPoint) { fits = false; origin = origin + d; keepInSight(); refresh() }
    private func keepInSight() {
        let r = slideRect, m = 60.0
        origin.x = min(bounds.maxX - m, max(m - r.width, origin.x)); origin.y = min(bounds.maxY - m, max(m - r.height, origin.y))
    }
    override func scrollWheel(with e: NSEvent) {
        if e.modifierFlags.contains(.command) { zoom(to: scale * exp(e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.005 : 0.05)), around: convert(e.locationInWindow, from: nil)); return }
        let k = e.hasPreciseScrollingDeltas ? 1.0 : 12
        guard !fits || e.modifierFlags.contains(.option) || slideRect.width > bounds.width else { return }
        pan(CGPoint(x: e.scrollingDeltaX * k, y: e.scrollingDeltaY * k))
    }
    override func magnify(with e: NSEvent) { zoom(to: scale * (1 + e.magnification), around: convert(e.locationInWindow, from: nil)) }

    // MARK: Typing in place
    private func layoutTyping() {
        guard let t = editor.typing, let e = editor.slide.element(t.id) else { typingHost.removeFromSuperview(); return }
        typingHost.show(t, of: e, in: self, scale: scale, at: toView) { [weak self] in self?.layoutTyping(); self?.needsDisplay = true }
    }

    // MARK: Drawing
    private func slidePicture(_ region: CGRect) -> CGImage? {
        let id = editor.typing?.id, s = editor.slide, size = slideRect.size
        if let p = picture, p.slide == s, p.region == region, p.size == size, p.typing == id { return p.image }
        var busy = false; if case .none = drag {} else { busy = true }
        let px = busy && slowest > 0.02 ? 1.0 : window?.backingScaleFactor ?? 2, r = slideRect, started = CACurrentMediaTime()
        guard let ctx = CGContext(data: nil, width: max(1, Int((region.width * px).rounded())), height: max(1, Int((region.height * px).rounded())), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        ctx.translateBy(x: -(region.minX - r.minX) * px, y: -(r.maxY - region.maxY) * px)
        drawSlide(s, without: id, ctx, CGSize(width: size.width * px, height: size.height * px), editor.context)
        slowest = max(CACurrentMediaTime() - started, slowest * 0.9)
        guard let img = ctx.makeImage() else { return nil }
        if px > 1 || !busy { picture = (s, region, size, id, img) }
        return img
    }
    override func draw(_ dirty: NSRect) {
        guard let ctx = NSGraphicsContext.current?.cgContext else { return }
        let r = slideRect, seen = r.intersection(bounds)
        if !seen.isEmpty {
            if !editor.slide.drawsBackground { checker(seen, ctx) }
            if let img = slidePicture(seen) { ctx.saveGState(); ctx.translateBy(x: 0, y: seen.maxY); ctx.scaleBy(x: 1, y: -1); ctx.draw(img, in: CGRect(x: seen.minX, y: 0, width: seen.width, height: seen.height)); ctx.restoreGState() }
        }
        ctx.setStrokeColor(NSColor(DS.line2).cgColor); ctx.setLineWidth(1); ctx.stroke(r.insetBy(dx: -0.5, dy: -0.5))
        if editor.slideID != nil {
            if options.showsGrid { grid(ctx, seen) }
            if options.showsGuides { for g in editor.slide.guides { line(g.isVertical, at: g.position, ctx, dash: true) } }
            objects(ctx)
            if aligns { alignment(ctx) }
            if let m = marquee { let v = m.applying(placement); ctx.setFillColor(NSColor(DS.hover).cgColor); ctx.fill(v); outline(CGPath(rect: v, transform: nil), ctx) }
            path(ctx)
        }
        if options.showsRulers { rulers(ctx) }
        if let t = readout { chip(t, at: pointer, ctx) }
    }
    private func line(_ vertical: Bool, at v: Double, _ ctx: CGContext, dash: Bool = false) {
        let p = toView(CGPoint(x: v, y: v)), m = CGMutablePath()
        if vertical { m.move(to: CGPoint(x: p.x.rounded() + 0.5, y: 0)); m.addLine(to: CGPoint(x: p.x.rounded() + 0.5, y: bounds.maxY)) } else { m.move(to: CGPoint(x: 0, y: p.y.rounded() + 0.5)); m.addLine(to: CGPoint(x: bounds.maxX, y: p.y.rounded() + 0.5)) }
        if dash { ctx.saveGState(); ctx.setAlpha(0.6) }; outline(m, ctx, dash: dash); if dash { ctx.restoreGState() }
    }
    /// Something is being put in its place.
    private var aligns: Bool { switch drag { case .move, .resize, .end, .point, .guide: true; default: nudged != nil } }
    /// The centre of the slide, quietly, and every line that what is dragged is on.
    private func alignment(_ ctx: CGContext) {
        let r = slideRect.insetBy(dx: -14, dy: -14), c = toView(CGPoint(x: slideSize.width / 2, y: slideSize.height / 2)), edge = bounds
        func draw(_ up: Bool, _ at: Double, _ from: CGRect, dash: Bool) {
            let v = at.rounded() + 0.5, m = CGMutablePath(); m.move(to: up ? CGPoint(x: v, y: from.minY) : CGPoint(x: from.minX, y: v)); m.addLine(to: up ? CGPoint(x: v, y: from.maxY) : CGPoint(x: from.maxX, y: v))
            ctx.saveGState(); if dash { ctx.setLineDash(phase: 0, lengths: [4, 4]) }
            ctx.addPath(m); ctx.setStrokeColor(NSColor.black.withAlphaComponent(dash ? 0.25 : 0.4).cgColor); ctx.setLineWidth(3); ctx.strokePath()
            ctx.addPath(m); ctx.setStrokeColor(NSColor(DS.guide).withAlphaComponent(dash ? 0.55 : 1).cgColor); ctx.setLineWidth(1); ctx.strokePath(); ctx.restoreGState()
        }
        draw(true, c.x, r, dash: true); draw(false, c.y, r, dash: true)
        for x in snapX { draw(true, toView(CGPoint(x: x, y: 0)).x, edge, dash: false) }; for y in snapY { draw(false, toView(CGPoint(x: 0, y: y)).y, edge, dash: false) }
    }
    /// After a step with the arrow keys the lines stay for a moment.
    private var nudged: DispatchWorkItem?
    private func showNudge() {
        let ids = Set(movable.map(\.id)), b = movable.map(\.bounds).reduce(CGRect.null) { $0.union($1) }; guard !b.isNull else { return }
        let t = targets(without: ids); snapX = Snapping.touched([b.minX, b.midX, b.maxX], t.x); snapY = Snapping.touched([b.minY, b.midY, b.maxY], t.y)
        nudged?.cancel(); let w = DispatchWorkItem { [weak self] in guard let self else { return }; self.nudged = nil; self.needsDisplay = true }; nudged = w; needsDisplay = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.9, execute: w)
    }
    private func grid(_ ctx: CGContext, _ seen: CGRect) {
        var step = options.gridStep; while step * scale < 6 { step *= 2 }
        let a = toSlide(seen.origin), b = toSlide(CGPoint(x: seen.maxX, y: seen.maxY)), m = CGMutablePath()
        for i in stride(from: (a.x / step).rounded(.up), through: b.x / step, by: 1) { let x = toView(CGPoint(x: i * step, y: 0)).x.rounded() + 0.5; m.move(to: CGPoint(x: x, y: seen.minY)); m.addLine(to: CGPoint(x: x, y: seen.maxY)) }
        for i in stride(from: (a.y / step).rounded(.up), through: b.y / step, by: 1) { let y = toView(CGPoint(x: 0, y: i * step)).y.rounded() + 0.5; m.move(to: CGPoint(x: seen.minX, y: y)); m.addLine(to: CGPoint(x: seen.maxX, y: y)) }
        ctx.addPath(m); ctx.setStrokeColor(NSColor(DS.line2).cgColor); ctx.setLineWidth(1); ctx.strokePath()
    }
    private func viewPath(_ p: CGPath, _ e: ProElement) -> CGPath { var t = e.placed.concatenating(placement); return p.copy(using: &t) ?? p }
    private func objects(_ ctx: CGContext) {
        for e in editor.elements where !e.isHidden {
            if let k = LinkKind(e), editor.typing?.id != e.id { tag(k.title, over: e, ctx) }
            if RichText.overflows(e) { warning(e, ctx) }
        }
        if editor.typing != nil, let e = editor.typing.flatMap({ editor.slide.element($0.id) }) { outline(viewPath(CGPath(rect: e.rect, transform: nil), e), ctx, dash: true); return }
        let picked = editor.selected
        for e in picked { outline(viewPath(CGPath(rect: e.rect, transform: nil), e), ctx, dash: e.isLocked || e.isHidden) }
        if case .points = editor.tool { return }
        for (_, p) in handles() { knob(p, ctx) }
        if let p = rotationKnob { knob(p, ctx, round: true) }
    }
    private func knob(_ p: CGPoint, _ ctx: CGContext, round: Bool = false, filled: Bool = true, size: Double = 8) {
        let r = CGRect(x: p.x - size / 2, y: p.y - size / 2, width: size, height: size), shape = round ? CGPath(ellipseIn: r, transform: nil) : CGPath(roundedRect: r, cornerWidth: 2, cornerHeight: 2, transform: nil)
        ctx.addPath(shape); ctx.setFillColor((filled ? NSColor.white : NSColor.black).cgColor); ctx.fillPath()
        ctx.addPath(shape); ctx.setStrokeColor((filled ? NSColor.black.withAlphaComponent(0.6) : NSColor.white).cgColor); ctx.setLineWidth(1); ctx.strokePath()
    }
    private static func label(_ s: String, _ color: Color = DS.ink) -> NSAttributedString { NSAttributedString(string: s, attributes: [.font: NSFont.monospacedDigitSystemFont(ofSize: 10, weight: .medium), .foregroundColor: NSColor(color)]) }
    private func chip(_ s: String, at p: CGPoint, _ ctx: CGContext) {
        let t = Self.label(s), z = t.size(); var r = CGRect(x: p.x + 14, y: p.y + 16, width: z.width + 14, height: z.height + 8)
        r.origin.x = min(r.minX, bounds.maxX - r.width - 4); r.origin.y = min(r.minY, bounds.maxY - r.height - 4)
        ctx.addPath(CGPath(roundedRect: r, cornerWidth: r.height / 2, cornerHeight: r.height / 2, transform: nil)); ctx.setFillColor(NSColor.black.withAlphaComponent(0.85).cgColor); ctx.fillPath()
        ctx.addPath(CGPath(roundedRect: r, cornerWidth: r.height / 2, cornerHeight: r.height / 2, transform: nil)); ctx.setStrokeColor(NSColor(DS.line2).cgColor); ctx.strokePath()
        t.draw(at: CGPoint(x: r.minX + 7, y: r.minY + 4))
    }
    /// Names the live source over an object whose words come from somewhere else.
    private func tag(_ s: String, over e: ProElement, _ ctx: CGContext) {
        let t = Self.label(s), z = t.size(), v = e.bounds.applying(placement), r = CGRect(x: v.minX, y: v.minY, width: min(z.width + 10, max(v.width, 30)), height: z.height + 4)
        ctx.saveGState(); ctx.clip(to: r); ctx.setFillColor(NSColor.black.withAlphaComponent(0.75).cgColor); ctx.fill(r); t.draw(at: CGPoint(x: r.minX + 5, y: r.minY + 2)); ctx.restoreGState()
    }
    private func warning(_ e: ProElement, _ ctx: CGContext) {
        let v = e.bounds.applying(placement), t = Self.label("Text is cut off", DS.warn), z = t.size(), r = CGRect(x: max(v.minX, v.maxX - z.width - 10), y: v.maxY - z.height - 4, width: z.width + 10, height: z.height + 4)
        ctx.setFillColor(NSColor.black.withAlphaComponent(0.8).cgColor); ctx.fill(r); t.draw(at: CGPoint(x: r.minX + 5, y: r.minY + 2))
    }
    private func path(_ ctx: CGContext) {
        if !draft.isEmpty {
            var pts = draft; if case .none = drag, editor.tool == .pen { let p = toSlide(pointer); pts.append(ProPathPoint(p.x, p.y)) }
            var t = placement; if let p = SlideRenderer.path(pts, closed: false, in: CGRect(x: 0, y: 0, width: 1, height: 1)).copy(using: &t) { outline(p, ctx, width: 1.5) }
            for (i, d) in draft.enumerated() { knob(toView(CGPoint(x: d.x, y: d.y)), ctx, round: true, filled: i == 0, size: 7) }
        }
        if case .freehand(let p) = drag, p.count > 1 { let m = CGMutablePath(); m.addLines(between: p.map(toView)); outline(m, ctx, width: 1.5) }
        if case .points(let id) = editor.tool, let e = editor.slide.element(id) {
            outline(viewPath(SlideRenderer.path(e, in: e.rect), e), ctx)
            for (i, p) in e.path.enumerated() {
                let at = toView(e.onSlide(p.x, p.y))
                if i == activePoint { for (x, y) in [(p.inX, p.inY), (p.outX, p.outY)] where x != p.x || y != p.y { let q = toView(e.onSlide(x, y)), m = CGMutablePath(); m.move(to: at); m.addLine(to: q); outline(m, ctx); knob(q, ctx, round: true, filled: false, size: 7) } }
                knob(at, ctx, round: p.isCurved, filled: i == activePoint, size: 8)
            }
        }
    }
    private func rulers(_ ctx: CGContext) {
        let w = ruler
        ctx.setFillColor(NSColor(DS.panel).cgColor); ctx.fill([CGRect(x: 0, y: 0, width: bounds.width, height: w), CGRect(x: 0, y: 0, width: w, height: bounds.height)])
        ctx.setFillColor(NSColor(DS.line).cgColor); ctx.fill([CGRect(x: w, y: w - 1, width: bounds.width, height: 1), CGRect(x: w - 1, y: w, width: 1, height: bounds.height)])
        let step = [10.0, 20, 50, 100, 200, 500, 1000, 2000].first { $0 * scale >= 52 } ?? 5000, minor = step / 5
        let font = NSFont.monospacedDigitSystemFont(ofSize: 9, weight: .regular), ink = NSColor(DS.ink3)
        func ticks(_ vertical: Bool) {
            let from = vertical ? toSlide(CGPoint(x: 0, y: w)).y : toSlide(CGPoint(x: w, y: 0)).x, to = vertical ? toSlide(CGPoint(x: 0, y: bounds.maxY)).y : toSlide(CGPoint(x: bounds.maxX, y: 0)).x
            for i in stride(from: (from / minor).rounded(.up), through: to / minor, by: 1) {
                let v = i * minor, big = Int(i) % 5 == 0, at = vertical ? toView(CGPoint(x: 0, y: v)).y : toView(CGPoint(x: v, y: 0)).x, len = big ? 6.0 : 3
                ctx.setFillColor(NSColor(big ? DS.ink4 : DS.line2).cgColor); ctx.fill(vertical ? CGRect(x: w - len - 1, y: at, width: len, height: 1) : CGRect(x: at, y: w - len - 1, width: 1, height: len))
                guard big else { continue }
                let t = NSAttributedString(string: "\(Int(v))", attributes: [.font: font, .foregroundColor: ink])
                if vertical { ctx.saveGState(); ctx.translateBy(x: 1, y: at + 3 + t.size().width); ctx.rotate(by: -.pi / 2); t.draw(at: .zero); ctx.restoreGState() } else { t.draw(at: CGPoint(x: at + 3, y: 1)) }
            }
        }
        ctx.saveGState(); ctx.clip(to: CGRect(x: w, y: 0, width: bounds.width - w, height: w)); ticks(false); ctx.restoreGState()
        ctx.saveGState(); ctx.clip(to: CGRect(x: 0, y: w, width: w, height: bounds.height - w)); ticks(true); ctx.restoreGState()
        ctx.setFillColor(NSColor(DS.panel).cgColor); ctx.fill(CGRect(x: 0, y: 0, width: w, height: w))
        if options.showsGuides { for g in editor.slide.guides { let p = toView(CGPoint(x: g.position, y: g.position)), at = g.isVertical ? CGPoint(x: p.x, y: w - 5) : CGPoint(x: w - 5, y: p.y); if (g.isVertical ? at.x : at.y) > w { knob(at, ctx, round: true, size: 7) } } }
    }

    // MARK: Handles
    /// Box pulled by the handles: one object, or all selected together.
    private var movable: [ProElement] { editor.selected.filter { !$0.isLocked && !$0.isHidden } }
    func handles() -> [(Handle, CGPoint)] {
        let list = movable; guard !list.isEmpty, editor.typing == nil, editor.tool == .select else { return [] }
        if list.count == 1, let e = list.first {
            if e.isLine { return e.path.enumerated().map { (Handle(dx: $0 == 0 ? -2 : 2, dy: 0), toView(e.onSlide($1.x, $1.y))) } }
            let small = min(e.frame.width, e.frame.height) * scale < 24
            return Handle.all.filter { !small || $0.dx != 0 && $0.dy != 0 }.map { ($0, toView($0.point(in: e.rect).applying(e.placed))) }
        }
        let box = list.map(\.bounds).reduce(CGRect.null) { $0.union($1) }
        return Handle.all.filter { $0.dx != 0 && $0.dy != 0 }.map { ($0, toView($0.point(in: box))) }
    }
    var rotationKnob: CGPoint? {
        guard editor.typing == nil, editor.tool == .select, movable.count == 1, let e = movable.first, !e.isLine else { return nil }
        let c = CGPoint(x: e.rect.midX, y: e.rect.midY), up = CGPoint(x: 0, y: -(e.rect.height / 2 + 22 / scale)).turned(e.rotation)
        return toView(c + up)
    }

    // MARK: Mouse
    override func mouseDown(with e: NSEvent) { window?.makeFirstResponder(self); down(convert(e.locationInWindow, from: nil), clicks: e.clickCount, e.modifierFlags) }
    override func mouseDragged(with e: NSEvent) { moved(convert(e.locationInWindow, from: nil), e.modifierFlags); autoscroll(with: e) }
    override func mouseUp(with e: NSEvent) { up(convert(e.locationInWindow, from: nil), e.modifierFlags) }
    override func otherMouseDown(with e: NSEvent) { drag = .pan(convert(e.locationInWindow, from: nil), origin) }
    override func otherMouseDragged(with e: NSEvent) { moved(convert(e.locationInWindow, from: nil), []) }
    override func otherMouseUp(with e: NSEvent) { drag = .none }

    /// What a drag takes: what is selected already, even behind others, otherwise the front-most.
    func hit(_ v: CGPoint) -> ProElement? {
        let p = toSlide(v), t = 5 / scale, list = editor.elements.reversed().filter { !$0.isHidden && !$0.isLocked && $0.covers(p, tolerance: t) }
        return list.first { editor.selection.contains($0.id) } ?? list.first
    }
    private func under(_ v: CGPoint) -> [ProElement] { let p = toSlide(v), t = 5 / scale; return editor.elements.reversed().filter { !$0.isHidden && $0.covers(p, tolerance: t) } }

    func down(_ v: CGPoint, clicks: Int = 1, _ m: NSEvent.ModifierFlags = []) {
        guard editor.slideID != nil else { return }
        pointer = v; let p = toSlide(v)
        if options.showsRulers, v.x < ruler || v.y < ruler { ruler(v); return }
        if let t = editor.typing {
            if let e = editor.slide.element(t.id), e.covers(p, tolerance: 0) { window?.makeFirstResponder(t.view); t.placeCaret(at: v, in: self); return }
            editor.endTyping()
        }
        switch editor.tool {
        case .freehand: drag = .freehand([p]); return
        case .pen:
            if clicks > 1 { finishPen(closed: false); return }
            if draft.count > 1, let f = draft.first, toView(CGPoint(x: f.x, y: f.y)).distance(v) < 9 { finishPen(closed: true); return }
            draft.append(ProPathPoint(p.x, p.y)); drag = .pen; needsDisplay = true; return
        case .points(let id): if points(id, v, clicks) { return }
        case .select: break
        }
        if clicks == 1 {
            if let k = rotationKnob, k.distance(v) < 9, let e = movable.first { let c = CGPoint(x: e.rect.midX, y: e.rect.midY); drag = .rotate(editor.slide, c, atan2(p.y - c.y, p.x - c.x) * 180 / .pi - e.rotation); return }
            if let (h, at) = handles().min(by: { $0.1.distance(v) < $1.1.distance(v) }), at.distance(v) < 9 {
                let list = movable
                if abs(h.dx) == 2 { drag = .end(h.dx < 0 ? 0 : 1, editor.slide); return }
                let one = list.count == 1 ? list[0] : nil, box = one?.rect ?? list.map(\.bounds).reduce(CGRect.null) { $0.union($1) }
                drag = .resize(h, p - (one.map { h.point(in: box).applying($0.placed) } ?? h.point(in: box)), editor.slide, box, one?.rotation ?? 0); return
            }
        }
        let list = under(v).filter { !$0.isLocked }
        // What is seen on top is meant. With ⌘ it is what the first click reached behind it.
        if clicks == 2, let e = m.contains(.command) ? hit(v) : list.first {
            if e.shape == .custom, !e.isTextBox { editor.selection = [e.id]; editor.tool = .points(e.id); needsDisplay = true } else { type(in: e.id, at: v) }
            return
        }
        // ⌘-click reaches what lies behind.
        if m.contains(.command), !list.isEmpty {
            let i = list.firstIndex { editor.selection.contains($0.id) }.map { ($0 + 1) % list.count } ?? 0
            editor.selection = [list[i].id]; drag = .press(p, nil); return
        }
        if let e = hit(v) {
            if m.contains(.shift) { if editor.selection.contains(e.id) { editor.selection.remove(e.id); drag = .none; return }; editor.selection.insert(e.id) }
            else if !editor.selection.contains(e.id) { editor.selection = [e.id] }
            // A click that does not become a drag chooses what lies on top.
            drag = .press(p, m.contains(.shift) ? nil : list.first?.id)
        } else if let g = options.showsGuides ? editor.slide.guides.first(where: { abs(($0.isVertical ? v.x - toView(CGPoint(x: $0.position, y: 0)).x : v.y - toView(CGPoint(x: 0, y: $0.position)).y)) < 4 }) : nil { drag = .guide(g.id)
        } else { let keep = m.contains(.shift) ? editor.selection : []; editor.selection = keep; drag = .marquee(p, keep) }
    }
    /// Starts typing with the caret where the click was.
    private func type(in id: String, at v: CGPoint) {
        editor.beginTyping(id)
        guard let t = editor.typing, t.id == id else { return }
        layoutTyping(); window?.makeFirstResponder(t.view); t.placeCaret(at: v, in: self)
    }
    private func ruler(_ v: CGPoint) {
        guard options.showsGuides, !(v.x < ruler && v.y < ruler) else { return }
        // Take a guide by its knob, or pull out a new one: from the top ruler a horizontal one, from the left a vertical one.
        let top = v.y < ruler
        if let g = editor.slide.guides.first(where: { $0.isVertical == top && abs((top ? v.x - toView(CGPoint(x: $0.position, y: 0)).x : v.y - toView(CGPoint(x: 0, y: $0.position)).y)) < 6 }) { drag = .guide(g.id); return }
        let p = toSlide(v), g = ProGuide(isVertical: !top, position: top ? p.y : p.x); var s = editor.slide; s.guides.append(g); drag = .guide(g.id); editor.preview("Add guide", s)
    }

    private func targets(without ids: Set<String>) -> Snapping {
        var t = Snapping(size: ProSize(slideSize.width, slideSize.height), others: editor.elements.filter { !ids.contains($0.id) && !$0.isHidden }.map(\.bounds), grid: options.showsGrid ? options.gridStep : nil)
        if options.showsGuides { for g in editor.slide.guides { if g.isVertical { t.x.append(g.position) } else { t.y.append(g.position) } } }
        return t
    }
    func moved(_ v: CGPoint, _ m: NSEvent.ModifierFlags = []) {
        pointer = v; let p = toSlide(v), free = m.contains(.command) || !options.snaps, near = 6 / scale
        snapX = []; snapY = []; readout = nil
        switch drag {
        case .none: return
        case .pan(let from, let was): fits = false; origin = was + (v - from); keepInSight(); refresh(); return
        case .press(let a, _):
            guard toView(a).distance(v) > 3, !movable.isEmpty else { return }
            if m.contains(.option) { editor.duplicate(shift: 0); editor.flush() }
            drag = .move(a, editor.slide, movable.map(\.bounds).reduce(CGRect.null) { $0.union($1) }); moved(v, m); return
        case .marquee(let a, let keep):
            let r = CGRect(x: min(a.x, p.x), y: min(a.y, p.y), width: abs(p.x - a.x), height: abs(p.y - a.y)); marquee = r
            editor.selection = keep.union(editor.elements.filter { !$0.isHidden && !$0.isLocked && $0.bounds.intersects(r) && !($0.bounds.contains(r) && !$0.bounds.insetBy(dx: 1, dy: 1).isEmpty && r.width < $0.bounds.width && r.height < $0.bounds.height) }.map(\.id))
        case .move(let a, let was, let box):
            var d = p - a; if m.contains(.shift) { if abs(d.x) > abs(d.y) { d.y = 0 } else { d.x = 0 } }
            let ids = Set(movable.map(\.id))
            let t = targets(without: ids), b = box.offsetBy(dx: d.x, dy: d.y)
            if !free {
                if !m.contains(.shift) || d.x != 0 { let s = Snapping.snap([b.minX, b.midX, b.maxX], to: t.x, grid: t.grid, within: near); d.x += s.shift; snapX = s.lines }
                if !m.contains(.shift) || d.y != 0 { let s = Snapping.snap([b.minY, b.midY, b.maxY], to: t.y, grid: t.grid, within: near); d.y += s.shift; snapY = s.lines }
            }
            if snapX.isEmpty { d.x = (box.minX + d.x).rounded() - box.minX; let a = box.offsetBy(dx: d.x, dy: 0); snapX = Snapping.touched([a.minX, a.midX, a.maxX], t.x) }
            if snapY.isEmpty { d.y = (box.minY + d.y).rounded() - box.minY; let a = box.offsetBy(dx: 0, dy: d.y); snapY = Snapping.touched([a.minY, a.midY, a.maxY], t.y) }
            var s = was, list = was.elements
            for i in list.indices where ids.contains(list[i].id) { var f = list[i].frame; f.x += d.x; f.y += d.y; list[i].frame = f }
            s.elements = list; editor.preview("Move", s)
            readout = "X \(Self.number(box.minX + d.x))   Y \(Self.number(box.minY + d.y))"
        case .resize(let h, let grab, let was, let box, let turn):
            let list = was.elements.filter { editor.selection.contains($0.id) && !$0.isLocked && !$0.isHidden }, one = list.count == 1
            var q = p - grab; let ratio = (one ? list[0].isAspectLocked : true) != m.contains(.shift)
            if !free, turn == 0 {
                let t = targets(without: Set(list.map(\.id)))
                if h.dx != 0 { let s = Snapping.snap([q.x], to: t.x, grid: t.grid, within: near); q.x += s.shift; snapX = s.lines }
                if h.dy != 0, !(ratio && h.dx != 0 && !snapX.isEmpty) { let s = Snapping.snap([q.y], to: t.y, grid: t.grid, within: near); q.y += s.shift; snapY = s.lines }
            }
            var f = Geometry.resize(box, rotation: turn, h, to: q, keepsRatio: ratio, fromCenter: m.contains(.option))
            if turn == 0, !ratio { // whole numbers read better; edges on a snap line stay on it
                if snapX.isEmpty, h.dx != 0 { let x = h.dx > 0 ? f.maxX.rounded() : f.minX.rounded(); if h.dx > 0 { f.size.width = max(1, x - f.minX) } else { f = CGRect(x: x, y: f.minY, width: max(1, f.maxX - x), height: f.height) } }
                if snapY.isEmpty, h.dy != 0 { let y = h.dy > 0 ? f.maxY.rounded() : f.minY.rounded(); if h.dy > 0 { f.size.height = max(1, y - f.minY) } else { f = CGRect(x: f.minX, y: y, width: f.width, height: max(1, f.maxY - y)) } }
            }
            var s = was, all = was.elements; let ids = Set(list.map(\.id))
            for i in all.indices where ids.contains(all[i].id) { all[i].setFrame(ProRect(one ? f : Geometry.rescale(all[i].rect, from: box, to: f))) }
            s.elements = all; editor.preview("Resize", s); readout = "\(Self.number(f.width)) × \(Self.number(f.height))"
        case .rotate(let was, let c, let start):
            var a = atan2(p.y - c.y, p.x - c.x) * 180 / .pi - start
            if m.contains(.shift) { a = (a / 15).rounded() * 15 } else if !free, abs(a - (a / 45).rounded() * 45) < 2 { a = (a / 45).rounded() * 45 }
            a = (a.truncatingRemainder(dividingBy: 360) + 360).truncatingRemainder(dividingBy: 360); a = (a * 10).rounded() / 10; if a == 360 { a = 0 }
            var s = was; if let id = movable.first?.id { s.edit(id) { $0.rotation = a } }
            editor.preview("Rotate", s); readout = "\(Self.number(a))°"
        case .end(let i, let was):
            guard let e = movable.first, let old = was.element(e.id), old.path.count == 2 else { return }
            let fixed = old.onSlide(old.path[1 - i].x, old.path[1 - i].y); var q = p
            if m.contains(.shift) { let d = q - fixed, a = (atan2(d.y, d.x) / (.pi / 12)).rounded() * (.pi / 12), len = hypot(d.x, d.y); q = CGPoint(x: fixed.x + cos(a) * len, y: fixed.y + sin(a) * len) }
            else if !free { let t = targets(without: [e.id]), a = Snapping.snap([q.x], to: t.x + [fixed.x], grid: t.grid, within: near), b = Snapping.snap([q.y], to: t.y + [fixed.y], grid: t.grid, within: near); q = CGPoint(x: q.x + a.shift, y: q.y + b.shift); snapX = a.lines; snapY = b.lines }
            var s = was; s.edit(e.id) { if i == 0 { $0.setLine(q, fixed) } else { $0.setLine(fixed, q) } }
            editor.preview("Move line end", s); readout = "\(Self.number(q.distance(fixed)))"
        case .guide(let id):
            var s = editor.slide; guard let i = s.guides.firstIndex(where: { $0.id == id }) else { return }
            var list = s.guides; let up = list[i].isVertical; var at = up ? p.x : p.y
            if !free { let t = targets(without: []), r = Snapping.snap([at], to: (up ? t.x : t.y).filter { $0 != list[i].position }, grid: t.grid, within: near); at += r.shift; if up { snapX = r.lines } else { snapY = r.lines } }
            list[i].position = at.rounded(); s.guides = list; editor.preview("Move guide", s); readout = Self.number(at.rounded())
        case .pen:
            guard var d = draft.last, toView(CGPoint(x: d.x, y: d.y)).distance(v) > 4 else { return }
            d.outX = p.x; d.outY = p.y; d.inX = 2 * d.x - p.x; d.inY = 2 * d.y - p.y; draft[draft.count - 1] = d
        case .freehand(let list): drag = .freehand(list + [p])
        case .point(let i, let part, let was, let id):
            guard let e = was.element(id), e.path.indices.contains(i) else { return }
            var pts = e.path, t = p
            if !free, part == 0 { let g = targets(without: [id]), a = Snapping.snap([t.x], to: g.x, grid: g.grid, within: near), b = Snapping.snap([t.y], to: g.y, grid: g.grid, within: near); t = CGPoint(x: t.x + a.shift, y: t.y + b.shift); snapX = a.lines; snapY = b.lines }
            let u = e.inOutline(t); var q = pts[i]
            switch part {
            case 0: let d = (u.x - q.x, u.y - q.y); q = q.map { ($0 + d.0, $1 + d.1) }
            case 1: q.inX = u.x; q.inY = u.y; if !m.contains(.option) { q.outX = 2 * q.x - u.x; q.outY = 2 * q.y - u.y }
            default: q.outX = u.x; q.outY = u.y; if !m.contains(.option) { q.inX = 2 * q.x - u.x; q.inY = 2 * q.y - u.y }
            }
            pts[i] = q; var s = was; s.edit(id) { $0.setPath(pts, closed: e.isPathClosed) }; editor.preview("Move point", s)
        }
        needsDisplay = true
    }
    func up(_ v: CGPoint, _ m: NSEvent.ModifierFlags = []) {
        let was = drag; drag = .none; marquee = nil; snapX = []; snapY = []; readout = nil
        switch was {
        case .press(_, let only): if let only, editor.selection != [only] { editor.selection = [only] }
        case .move, .end, .rotate: editor.commit()
        case .resize: // A box that follows its words takes their height back.
            var s = editor.slide; for id in editor.selection { s.edit(id) { SlideEditor.settle(&$0) } }; editor.preview("Resize", s); editor.commit()
        case .guide(let id):
            // Dropped back on the ruler or off the canvas: gone.
            if v.x < ruler || v.y < ruler || !bounds.contains(v), !options.showsRulers || !bounds.contains(v) || v.x < ruler || v.y < ruler { var s = editor.slide; s.guides.removeAll { $0.id == id }; editor.preview("Remove guide", s) }
            editor.commit()
        case .freehand(let list):
            if list.count > 2 {
                let closes = toView(list.first!).distance(toView(list.last!)) < 14 && list.count > 12
                editor.insertPath(Geometry.smooth(list, tolerance: 1.5 / scale, closed: closes), closed: closes); editor.commit()
            }
            editor.tool = .select
        case .point(_, _, _, let id): if let e = editor.slide.element(id) { var s = editor.slide; s.edit(id) { $0.reshape(e.path, closed: e.isPathClosed) }; editor.preview("Move point", s) }; editor.commit()
        default: break
        }
        needsDisplay = true
    }
    static func number(_ v: Double) -> String { let r = (v * 10).rounded() / 10; return r == r.rounded() ? "\(Int(r))" : String(format: "%.1f", r) }

    // MARK: Points of an outline
    func finishPen(closed: Bool) {
        let pts = draft; draft = []; drag = .none; editor.insertPath(pts, closed: closed); editor.commit(); editor.tool = .select
    }
    /// Handles a click while points are being edited; false when it hit nothing of the outline.
    private func points(_ id: String, _ v: CGPoint, _ clicks: Int) -> Bool {
        guard let e = editor.slide.element(id) else { return false }
        let pts = e.path
        if let i = activePoint, pts.indices.contains(i) {
            for (part, x, y) in [(1, pts[i].inX, pts[i].inY), (2, pts[i].outX, pts[i].outY)] where x != pts[i].x || y != pts[i].y { if toView(e.onSlide(x, y)).distance(v) < 8 { drag = .point(i, part, editor.slide, id); return true } }
        }
        if let i = pts.indices.min(by: { toView(e.onSlide(pts[$0].x, pts[$0].y)).distance(v) < toView(e.onSlide(pts[$1].x, pts[$1].y)).distance(v) }), toView(e.onSlide(pts[i].x, pts[i].y)).distance(v) < 9 {
            activePoint = i
            if clicks == 2 { toggleCurve(i) } else { drag = .point(i, 0, editor.slide, id) }
            needsDisplay = true; return true
        }
        if clicks == 2, let (i, t) = nearest(e, v) { addPoint(e, after: i, t); return true }
        if nearest(e, v) != nil { return true }
        if hit(v)?.id != id { editor.tool = .select; return false }
        return true
    }
    private static func bezier(_ a: ProPathPoint, _ b: ProPathPoint, _ t: Double) -> (ProPathPoint, ProPathPoint, ProPathPoint) {
        func mix(_ p: (Double, Double), _ q: (Double, Double)) -> (Double, Double) { (p.0 + (q.0 - p.0) * t, p.1 + (q.1 - p.1) * t) }
        let p0 = (a.x, a.y), p1 = (a.outX, a.outY), p2 = (b.inX, b.inY), p3 = (b.x, b.y)
        if p0 == p1, p2 == p3 { let m = mix(p0, p3); return (a, ProPathPoint(m.0, m.1), b) }
        let q0 = mix(p0, p1), q1 = mix(p1, p2), q2 = mix(p2, p3), r0 = mix(q0, q1), r1 = mix(q1, q2), s = mix(r0, r1)
        var a = a, b = b; a.outX = q0.0; a.outY = q0.1; b.inX = q2.0; b.inY = q2.1
        return (a, ProPathPoint(x: s.0, y: s.1, inX: r0.0, inY: r0.1, outX: r1.0, outY: r1.1), b)
    }
    private func nearest(_ e: ProElement, _ v: CGPoint) -> (Int, Double)? {
        let pts = e.path; var best: (Int, Double, Double)?
        for i in 0..<(e.isPathClosed ? pts.count : pts.count - 1) { for n in 1..<24 {
            let t = Double(n) / 24, m = Self.bezier(pts[i], pts[(i + 1) % pts.count], t).1, d = toView(e.onSlide(m.x, m.y)).distance(v)
            if d < best?.2 ?? 10 { best = (i, t, d) }
        } }
        return best.map { ($0.0, $0.1) }
    }
    private func addPoint(_ e: ProElement, after i: Int, _ t: Double) {
        var pts = e.path; let j = (i + 1) % pts.count, (a, m, b) = Self.bezier(pts[i], pts[j], t)
        pts[i] = a; pts[j] = b; pts.insert(m, at: i + 1); activePoint = i + 1
        editor.apply("Add point") { $0.edit(e.id) { $0.setPath(pts, closed: e.isPathClosed) } }; editor.commit()
    }
    private func toggleCurve(_ i: Int) {
        guard case .points(let id) = editor.tool, let e = editor.slide.element(id), e.path.indices.contains(i) else { return }
        var pts = e.path; let n = pts.count, p = pts[i]
        if p.isCurved { pts[i] = ProPathPoint(p.x, p.y) } else {
            let a = pts[(i - 1 + n) % n], b = pts[(i + 1) % n], d = ((b.x - a.x) / 6, (b.y - a.y) / 6)
            pts[i] = ProPathPoint(x: p.x, y: p.y, inX: p.x - d.0, inY: p.y - d.1, outX: p.x + d.0, outY: p.y + d.1)
        }
        editor.apply(p.isCurved ? "Straighten point" : "Curve point") { $0.edit(id) { $0.reshape(pts, closed: e.isPathClosed) } }; editor.commit()
    }
    private func deletePoint() -> Bool {
        guard case .points(let id) = editor.tool, let i = activePoint, let e = editor.slide.element(id), e.path.count > 2 else { return false }
        var pts = e.path; pts.remove(at: i); activePoint = nil
        editor.apply("Delete point") { $0.edit(id) { $0.reshape(pts, closed: e.isPathClosed) } }; editor.commit(); return true
    }

    // MARK: Pointer
    override func updateTrackingAreas() { super.updateTrackingAreas(); trackingAreas.forEach(removeTrackingArea); addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .cursorUpdate, .activeInKeyWindow, .inVisibleRect], owner: self)) }
    override func mouseMoved(with e: NSEvent) { pointer = convert(e.locationInWindow, from: nil); if editor.tool == .pen, !draft.isEmpty { needsDisplay = true }; cursor().set() }
    override func cursorUpdate(with e: NSEvent) { pointer = convert(e.locationInWindow, from: nil); cursor().set() }
    private func cursor() -> NSCursor {
        if options.showsRulers, pointer.x < ruler || pointer.y < ruler { return pointer.x < ruler ? .resizeLeftRight : .resizeUpDown }
        if editor.tool == .pen || editor.tool == .freehand { return .crosshair }
        if rotationKnob.map({ $0.distance(pointer) < 9 }) == true { return .pointingHand }
        if let h = handles().first(where: { $0.1.distance(pointer) < 9 })?.0 { return h.dx != 0 && h.dy != 0 || abs(h.dx) == 2 ? .crosshair : h.dx != 0 ? .resizeLeftRight : .resizeUpDown }
        return .arrow
    }

    // MARK: Keyboard and menus
    override func keyDown(with e: NSEvent) { if !press(e.keyCode, e.modifierFlags) { interpretKeyEvents([e]) } }
    func press(_ code: UInt16, _ m: NSEvent.ModifierFlags = []) -> Bool {
        let step = m.contains(.shift) ? 10.0 : 1
        // Control works like Command for the clipboard.
        if m.intersection([.command, .control, .option, .shift]) == .control { switch code { case 7: cut(nil); case 8: copy(nil as Any?); case 9: paste(nil); default: return false }; return true }
        switch code {
        case 123, 124, 125, 126:
            guard !m.contains(.command) else { return false }
            let d = [123: (-step, 0.0), 124: (step, 0), 125: (0, step), 126: (0, -step)][code]!
            if editor.selection.isEmpty { if code == 126 || code == 125 { editor.step(code == 125 ? 1 : -1) }; return true }
            editor.applySelected("Move") { $0.frame = ProRect($0.frame.x + d.0, $0.frame.y + d.1, $0.frame.width, $0.frame.height) }; editor.commit(); showNudge()
        case 116: editor.step(-1); case 121: editor.step(1)
        case 51, 117: if editor.tool == .pen, !draft.isEmpty { draft.removeLast(); needsDisplay = true } else if !deletePoint() { editor.delete(); editor.commit() }
        case 48: editor.selectNext(m.contains(.shift) ? -1 : 1)
        case 53:
            if case .none = drag {} else { drag = .none; marquee = nil; snapX = []; snapY = []; readout = nil; editor.cancel(); needsDisplay = true; return true }
            if !draft.isEmpty { draft = []; needsDisplay = true } else if editor.tool != .select { editor.tool = .select } else { editor.selection = [] }
        case 36, 76:
            if editor.tool == .pen, draft.count > 1 { finishPen(closed: false) } else if editor.tool != .select { editor.tool = .select } else if editor.selection.count == 1 { editor.beginTyping(editor.selection.first!) }
        default: return false
        }
        return true
    }
    override func performKeyEquivalent(with e: NSEvent) -> Bool {
        guard window?.firstResponder === self || editor.typing?.view === window?.firstResponder, e.modifierFlags.contains(.command) else { return super.performKeyEquivalent(with: e) }
        return EditorCommand.run(e, on: editor) || super.performKeyEquivalent(with: e)
    }
    @objc func copy(_ s: Any?) { editor.copy() }
    @objc func cut(_ s: Any?) { editor.cut(); editor.commit() }
    @objc func paste(_ s: Any?) { editor.paste(); editor.commit() }
    @objc override func selectAll(_ s: Any?) { editor.selectAll() }
    override func menu(for e: NSEvent) -> NSMenu? {
        window?.makeFirstResponder(self)
        let v = convert(e.locationInWindow, from: nil), below = under(v)
        if let h = hit(v) { if !editor.selection.contains(h.id) { editor.selection = [h.id] } } else { editor.selection = [] }
        return EditorCommand.contextMenu(editor, under: below)
    }

    // MARK: Files dropped on the canvas
    override func draggingEntered(_ i: NSDraggingInfo) -> NSDragOperation { editor.slideID == nil ? [] : .copy }
    override func performDragOperation(_ i: NSDraggingInfo) -> Bool {
        let p = i.draggingPasteboard, at = toSlide(convert(i.draggingLocation, from: nil))
        if let d = p.data(forType: NSPasteboard.PasteboardType(DragKind.mediaItem)), let m = try? JSONDecoder().decode(MediaItem.self, from: d) { editor.insertFiles([URL(fileURLWithPath: m.path)], at: at); editor.commit(); return true }
        if let urls = p.readObjects(forClasses: [NSURL.self], options: [.urlReadingFileURLsOnly: true]) as? [URL], !urls.isEmpty { editor.insertFiles(urls, at: at); editor.commit(); return true }
        editor.paste(from: p); editor.commit(); return true
    }
}
/// Holds the text view being typed in: its own coordinates are the text's, whatever the zoom.
final class TypingHost: NSView {
    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { false }
    /// Puts the words of `t` over `canvas`, exactly where the slide draws `e`. `changed` runs after every key.
    func show(_ t: TypingSession, of e: ProElement, in canvas: NSView, scale: Double, at toView: (CGPoint) -> CGPoint, changed: @escaping () -> Void) {
        let stored = t.text
        // The words are laid out by the same rules as the drawing, from what is typed so far.
        var plain = e; plain.lineTransform = .none
        if stored.length > 0 { RichText.store(stored, in: &plain) } else { RichText.store(NSAttributedString(string: "x", attributes: RichText.baseAttributes(e)), in: &plain) }
        let l = TextLayout(plain), k = l.scale, view = t.view
        if superview !== canvas {
            canvas.addSubview(self); subviews.forEach { $0.removeFromSuperview() }; addSubview(view); t.onChange = changed
            DispatchQueue.main.async { [weak self, weak canvas] in guard let self, self.superview === canvas, view.superview === self else { return }; canvas?.window?.makeFirstResponder(view) }
        } else if view.superview !== self { subviews.forEach { $0.removeFromSuperview() }; addSubview(view); t.onChange = changed; canvas.window?.makeFirstResponder(view) }
        let area = CGRect(x: l.area.minX, y: l.top, width: l.area.width, height: max(l.height, 1)), inner = CGSize(width: area.width / k, height: area.height / k)
        let a = toView(CGPoint(x: area.minX, y: area.minY))
        frameCenterRotation = 0
        frame = CGRect(x: a.x, y: a.y, width: area.width * scale, height: area.height * scale)
        setBoundsSize(inner)
        view.textContainer?.size = CGSize(width: inner.width, height: 1e7); view.frame = CGRect(origin: .zero, size: inner)
        if e.rotation != 0 {
            // Turn around the middle of the box, not of the words.
            let c = CGPoint(x: area.midX, y: area.midY), m = CGPoint(x: e.rect.midX, y: e.rect.midY), to = toView((c - m).turned(e.rotation) + m)
            setFrameOrigin(CGPoint(x: to.x - frame.width / 2, y: to.y - frame.height / 2)); frameCenterRotation = e.rotation
        }
    }
}

// MARK: Drawing shared by every place where a slide is edited
/// The slide as the audience gets it, but without the words of the object being typed in.
@MainActor func drawSlide(_ s: ProSlide, without id: String?, _ ctx: CGContext, _ size: CGSize, _ context: AppContext) {
    var draw = SlideRenderer(); draw.hidesText = { $0.id == id }
    draw.image = { m in context.resolve(m.url).flatMap { ImageCache.shared.image($0, from: m.start) } ?? m.url.flatMap { MissingFile.picture($0.lastPathComponent) } }
    draw.draw(LiveValues(context).withTimers(s), in: ctx, size: size)
}
/// White over a dark edge, so it reads on any slide.
@MainActor func outline(_ p: CGPath, _ ctx: CGContext, dash: Bool = false, width: Double = 1) {
    ctx.saveGState(); ctx.setLineJoin(.round)
    ctx.addPath(p); ctx.setStrokeColor(NSColor.black.withAlphaComponent(0.55).cgColor); ctx.setLineWidth(width + 2); ctx.strokePath()
    if dash { ctx.setLineDash(phase: 0, lengths: [4, 3]) }
    ctx.addPath(p); ctx.setStrokeColor(NSColor(DS.ink).cgColor); ctx.setLineWidth(width); ctx.strokePath()
    ctx.restoreGState()
}
/// Shows through where the slide has no background.
@MainActor func checker(_ r: CGRect, _ ctx: CGContext) {
    ctx.setFillColor(NSColor(DS.bg).cgColor); ctx.fill(r); ctx.setFillColor(NSColor(DS.raised).cgColor)
    let s = 10.0; var cells: [CGRect] = []
    for j in 0..<Int((r.height / s).rounded(.up)) { for i in 0..<Int((r.width / s).rounded(.up)) where (i + j) % 2 == 0 { cells.append(CGRect(x: r.minX + Double(i) * s, y: r.minY + Double(j) * s, width: s, height: s).intersection(r)) } }
    ctx.fill(cells)
}

struct CanvasHost: NSViewRepresentable {
    let editor: SlideEditor
    func makeNSView(context: Context) -> CanvasView { CanvasView(editor, options: .shared) }
    func updateNSView(_ v: CanvasView, context: Context) {}
}

/// Stands in the editor for a picture or video whose file is gone. It is never shown to the audience.
@MainActor enum MissingFile {
    private static var made: [String: CGImage] = [:]
    static func picture(_ name: String) -> CGImage? {
        if let m = made[name] { return m }
        let size = CGSize(width: 960, height: 540)
        guard let ctx = CGContext(data: nil, width: 960, height: 540, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        NSGraphicsContext.saveGraphicsState(); defer { NSGraphicsContext.restoreGraphicsState() }
        NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: false)
        NSColor(white: 0.13, alpha: 1).setFill(); CGRect(origin: .zero, size: size).fill()
        let edge = NSBezierPath(rect: CGRect(x: 6, y: 6, width: 948, height: 528)); edge.lineWidth = 4; edge.setLineDash([24, 16], count: 2, phase: 0); NSColor(white: 1, alpha: 0.35).setStroke(); edge.stroke()
        let p = NSMutableParagraphStyle(); p.alignment = .center; p.lineBreakMode = .byTruncatingMiddle
        for (text, y, size, white) in [("File not found", 270.0, 44.0, 0.95), (name, 205, 30, 0.6)] {
            (text as NSString).draw(in: CGRect(x: 60, y: y, width: 840, height: size * 1.4), withAttributes: [.font: NSFont.systemFont(ofSize: size, weight: .medium), .foregroundColor: NSColor(white: white, alpha: 1), .paragraphStyle: p])
        }
        made[name] = ctx.makeImage(); return made[name]
    }
}
