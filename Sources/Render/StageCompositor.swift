import AppKit
import Combine
import Core
import ProFormat

/// The layout a stage screen shows, drawn box by box: only a box whose value changed is drawn again.
@MainActor public final class StageCompositor: ScreenPicture {
    public let root: CALayer
    public var screenID: UUID { didSet { if screenID != oldValue { refresh(animated: false) } } }
    /// Shows this layout instead of the screen's own, for the layout editor.
    public var layout: StageLayoutSpec? { didSet { if layout != oldValue { refresh(animated: false) } } }
    public var isKey = false { didSet { if isKey != oldValue { root.isOpaque = !isKey; refresh(animated: false) } } }
    private let context: AppContext
    private let canvas = CALayer()
    private var boxes: [UUID: BoxNode] = [:]
    private var bag: Set<AnyCancellable> = []
    private var isScheduled = false, clock: Timer?
    private var size = CGSize.zero, scale = 2.0, canvasSize = CGSize(width: 1920, height: 1080)
    private var sharpen: DispatchWorkItem?

    public init(context: AppContext, screenID: UUID, root: CALayer = CALayer()) {
        self.context = context; self.screenID = screenID; self.root = root
        root.masksToBounds = true; root.isOpaque = true
        canvas.actions = noActions; canvas.anchorPoint = .zero; canvas.masksToBounds = true
        root.addSublayer(canvas)
        let ws = context.workspace
        Publishers.MergeMany([context.live.objectWillChange.eraseToAnyPublisher(), ws.screens.objectWillChange.eraseToAnyPublisher(), ws.stageLayouts.objectWillChange.eraseToAnyPublisher(), ws.timers.objectWillChange.eraseToAnyPublisher()])
            .sink { [weak self] _ in self?.schedule() }.store(in: &bag)
        let t = Timer(fire: Date(timeIntervalSinceReferenceDate: Date.timeIntervalSinceReferenceDate.rounded(.up)), interval: 1, repeats: true) { [weak self] t in
            guard let self else { t.invalidate(); return }
            MainActor.assumeIsolated { self.schedule() }
        }
        t.tolerance = 0.01; clock = t
        RunLoop.main.add(t, forMode: .common)
    }
    deinit { clock?.invalidate() }
    private func schedule() {
        guard !isScheduled else { return }
        isScheduled = true
        DispatchQueue.main.async { [weak self] in MainActor.assumeIsolated { self?.isScheduled = false; self?.refresh(sync: false) } }
    }
    public func resize(to new: CGSize, scale s: Double) {
        guard new != size || s != scale else { return }
        let first = size == .zero
        size = new; scale = s
        arrange()
        if first { return }
        sharpen?.cancel()
        let work = DispatchWorkItem { [weak self] in MainActor.assumeIsolated { self?.refresh(sync: false) } }
        sharpen = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.12, execute: work)
    }
    public func refresh(animated: Bool = true) { refresh(sync: true) }

    private var fit: Double { min(size.width / max(canvasSize.width, 1), size.height / max(canvasSize.height, 1)) }
    private func arrange() {
        CATransaction.begin(); CATransaction.setDisableActions(true); defer { CATransaction.commit() }
        func snap(_ v: Double) -> Double { (v * scale).rounded() / scale }
        canvas.bounds = CGRect(origin: .zero, size: canvasSize)
        canvas.transform = CATransform3DMakeScale(fit, fit, 1)
        canvas.position = CGPoint(x: snap((size.width - canvasSize.width * fit) / 2), y: snap((size.height - canvasSize.height * fit) / 2))
    }
    private func refresh(sync: Bool) {
        guard size.width >= 1, size.height >= 1 else { return }
        let start = CACurrentMediaTime(); defer { RenderStatistics.shared.blocked(CACurrentMediaTime() - start) }
        let spec = layout ?? Self.layout(for: screenID, in: context.workspace), now = CGSize(width: max(1, spec.size.width), height: max(1, spec.size.height))
        if now != canvasSize || canvas.bounds.size != now { canvasSize = now; arrange() }
        CATransaction.begin(); CATransaction.setDisableActions(true)
        let ground = isKey ? CGColor(gray: 0, alpha: 0) : spec.background.cg
        if root.backgroundColor != ground { root.backgroundColor = ground }
        let values = StageValues(context), all = values.boxes(of: spec, screen: screenID), wanted = Set(all.map(\.id))
        for (id, n) in boxes where !wanted.contains(id) { n.layer.removeFromSuperlayer(); boxes[id] = nil }
        for (z, b) in all.enumerated() {
            let n = boxes[b.id] ?? { let n = BoxNode(context: context); boxes[b.id] = n; canvas.addSublayer(n.layer); return n }()
            n.layer.zPosition = Double(z)
            n.layer.frame = CGRect(x: b.frame.x, y: canvasSize.height - b.frame.y - b.frame.height, width: max(1, b.frame.width), height: max(1, b.frame.height))
            n.show(b, values, pixels: fit * scale, sync: sync)
        }
        CATransaction.commit()
    }
    /// The assigned layout, else the first one, else a built-in one, so a stage screen is never blank by accident.
    public static func layout(for screen: UUID, in ws: Workspace) -> StageLayoutSpec {
        let id = ws.screens.items.first { $0.id == screen }?.stageLayout
        return ws.stageLayouts.items.first { $0.id == id } ?? ws.stageLayouts.items.first ?? StageLayoutSpec.currentAndNext
    }
}

/// What a box of a stage layout shows.
@MainActor public struct StageValues {
    public enum Value: Equatable { case text(String, ProColor?), slide(ProSlide), screen(UUID), file(URL), nothing }
    let context: AppContext, live: LiveValues
    /// Fixed boxes added by the app: a message to the stage is never lost because a layout has no place for it.
    static let messageBox = UUID(uuidString: "A3100000-0000-4000-8000-0000000000A1")!
    public init(_ c: AppContext) { context = c; live = LiveValues(c) }

    public func value(_ c: StageLayoutSpec.Content) -> Value {
        let on = context.live
        func text(_ s: String, _ color: ProColor? = nil) -> Value { .text(s, color) }
        switch c {
        case .text(let s): return text(s)
        case .currentSlideText: return text(LiveValues.words(on.slide?.slide))
        case .nextSlideText: return text(LiveValues.words(on.slide?.next))
        case .currentSlideImage: return on.slide.map { .slide($0.slide) } ?? .nothing
        case .nextSlideImage: return on.slide?.next.map { .slide($0) } ?? .nothing
        case .currentNotes: return text(RichText.parse(on.slide?.slide.notesRTF).string)
        case .nextNotes: return text(RichText.parse(on.slide?.next?.notesRTF).string)
        case .clock: return text(LiveValues.clock.string(from: Date()))
        case .timer(let id): return text(on.timerText[id] ?? "", on.timerColor[id])
        case .videoCountdown: return text(on.videoRemaining.map(LiveValues.duration) ?? "")
        case .audioCountdown: return text(on.audioRemaining.map(LiveValues.duration) ?? "")
        case .stageMessage: return text(on.stageMessage)
        case .screenPreview(let id): return context.workspace.screens.items.contains { $0.id == id && !$0.isStage } ? .screen(id) : .nothing
        case .groupName: return text(on.slide?.groupName ?? "")
        case .slideCount: return text(on.slide.map { "\($0.index + 1) / \($0.total)" } ?? "")
        case .presentationName: return text(on.slide?.document?.deletingPathExtension().lastPathComponent ?? "")
        case .chordChart: return chart().map { .file($0) } ?? .nothing
        case .timecode: return text(on.timecode)
        case .captureStatus: return text(LiveValues.recording(on.isRecording), on.isRecording ? ProColor(1, 0.28, 0.24) : nil)
        }
    }
    /// The chart attached to the slide, else the one of the whole presentation. Both are references to a picture or PDF.
    private func chart() -> URL? {
        guard let s = context.live.slide else { return nil }
        let own = s.slide.raw.message(4), whole = s.document.flatMap { try? context.documents.document($0).content.raw.message(9) }
        for m in [own, whole].compactMap({ $0 }) {
            if let u = m.string(1).flatMap({ URL(string: $0) ?? URL(fileURLWithPath: $0) }), let found = context.resolve(u) { return found }
        }
        return nil
    }
    func boxes(of spec: StageLayoutSpec, screen: UUID) -> [StageLayoutSpec.Box] {
        var all = spec.boxes
        if !context.live.stageMessage.isEmpty, !all.contains(where: { $0.content == .stageMessage }) {
            let w = spec.size.width, h = spec.size.height
            var b = StageLayoutSpec.Box(.stageMessage, frame: ProRect(0, h * 0.84, w, h * 0.16))
            b.id = Self.messageBox; b.size = h * 0.09; all.append(b)
        }
        return all
    }
}

@MainActor private final class BoxNode {
    let layer = CALayer()
    private let picture = CALayer()
    private let context: AppContext
    private var screen: OutputCompositor?
    private struct State: Equatable, @unchecked Sendable { var box: StageLayoutSpec.Box; var value: StageValues.Value; var pixels: Double; var live: [String] }
    private var state: State?

    init(context: AppContext) {
        self.context = context
        for l in [layer, picture] { l.actions = noActions }
        layer.masksToBounds = true; picture.contentsGravity = .resize; picture.anchorPoint = .zero
        layer.addSublayer(picture)
    }
    func show(_ b: StageLayoutSpec.Box, _ values: StageValues, pixels: Double, sync: Bool) {
        let v = values.value(b.content)
        var live: [String] = []
        if case .slide(let s) = v { live = values.live.signature(s) }
        let new = State(box: b, value: v, pixels: pixels, live: live)
        if case .screen(let id) = v { show(screen: id, in: b, pixels: pixels) } else if let s = screen { s.root.removeFromSuperlayer(); screen = nil }
        guard new != state else { return }
        state = new
        layer.backgroundColor = b.id == StageValues.messageBox ? ProColor(1, 0.28, 0.24).cg : nil
        picture.frame = CGRect(origin: .zero, size: layer.bounds.size)
        let job = BoxJob(box: b, value: v, pixels: pixels, slide: slideJobs(v, b, pixels, values.live))
        if sync { put(job.draw(), for: new); return }
        BoxJob.queue.async { [weak self] in
            let t = CACurrentMediaTime(), img = job.draw()
            RenderStatistics.shared.drew(CACurrentMediaTime() - t)
            DispatchQueue.main.async { MainActor.assumeIsolated { self?.put(img, for: new) } }
        }
    }
    private func put(_ img: CGImage?, for s: State) {
        guard state == s else { return }
        CATransaction.begin(); CATransaction.setDisableActions(true); picture.contents = img; CATransaction.commit()
    }
    private func slideJobs(_ v: StageValues.Value, _ b: StageLayoutSpec.Box, _ pixels: Double, _ live: LiveValues) -> [PartJob] {
        guard case .slide(let s) = v else { return [] }
        let plan = SlidePlan(s), k = min(b.frame.width / plan.canvas.width, b.frame.height / plan.canvas.height) * pixels
        return plan.parts.flatMap { p -> [PartJob] in
            var p = p; p.kind = .still // scrolling text stands still in a small picture
            return SlideNode.jobs(p, live.content(of: p, in: s), plan: plan, scale: k, context: context).jobs
        }
    }
    private func show(screen id: UUID, in b: StageLayoutSpec.Box, pixels: Double) {
        let s = screen ?? OutputCompositor(context: context, screenID: id)
        if screen == nil { screen = s; s.root.anchorPoint = .zero; s.root.actions = noActions; layer.addSublayer(s.root) }
        if s.screenID != id { s.screenID = id }
        let size = context.workspace.screens.items.first { $0.id == id }?.size ?? ProSize(1920, 1080), k = min(b.frame.width / max(size.width, 1), b.frame.height / max(size.height, 1))
        let own = CGSize(width: size.width * k, height: size.height * k)
        s.root.bounds = CGRect(origin: .zero, size: own); s.root.position = CGPoint(x: (b.frame.width - own.width) / 2, y: (b.frame.height - own.height) / 2)
        let isNew = state == nil
        s.resize(to: own, scale: pixels)
        if isNew { s.refresh(animated: false) }
    }
}

private struct BoxJob: @unchecked Sendable {
    static let queue = DispatchQueue(label: "app.amvon.stage", qos: .userInitiated, attributes: .concurrent)
    var box: StageLayoutSpec.Box, value: StageValues.Value, pixels: Double, slide: [PartJob]

    func draw() -> CGImage? {
        let w = box.frame.width * pixels, h = box.frame.height * pixels
        guard w >= 1, h >= 1 else { return nil }
        switch value {
        case .nothing, .screen: return nil
        case .text(let s, let color):
            guard !s.isEmpty else { return nil }
            var e = ProElement(name: "", frame: ProRect(0, 0, box.frame.width, box.frame.height),
                               rtf: NSAttributedString(string: s, attributes: RichText.attributes(font: box.font, size: box.size, color: color ?? box.color, alignment: ProElement.Alignment(rawValue: box.alignment) ?? .center)).rtfData)
            e.textScaling = box.fitsText ? .fontDown : .none
            var slide = ProSlide(size: ProSize(box.frame.width, box.frame.height)); slide.elements = [e]
            return SlideRenderer().image(slide, pixels: CGSize(width: w, height: h))
        case .slide(let s):
            guard let ctx = PartJob.context(CGSize(width: w.rounded(), height: h.rounded())) else { return nil }
            let k = min(w / max(s.size.width, 1), h / max(s.size.height, 1)), own = CGSize(width: s.size.width * k, height: s.size.height * k)
            ctx.translateBy(x: (w - own.width) / 2, y: (h - own.height) / 2)
            ctx.setFillColor(s.drawsBackground ? s.background.cg : CGColor(gray: 0, alpha: 1)); ctx.fill(CGRect(origin: .zero, size: own))
            for p in slide.compactMap({ $0.draw() }) { ctx.draw(p.image, in: CGRect(x: p.frame.minX * k, y: own.height - p.frame.maxY * k, width: p.frame.width * k, height: p.frame.height * k)) }
            return ctx.makeImage()
        case .file(let u):
            guard let ctx = PartJob.context(CGSize(width: w.rounded(), height: h.rounded())) else { return nil }
            let all = CGRect(x: 0, y: 0, width: w, height: h)
            func fitted(_ s: CGSize) -> CGRect { let k = min(w / max(s.width, 1), h / max(s.height, 1)); return CGRect(x: (w - s.width * k) / 2, y: (h - s.height * k) / 2, width: s.width * k, height: s.height * k) }
            if u.pathExtension.lowercased() == "pdf" {
                guard let page = CGPDFDocument(u as CFURL)?.page(at: 1) else { return nil }
                let b = page.getBoxRect(.cropBox), r = fitted(b.size)
                ctx.setFillColor(.white); ctx.fill(r); ctx.clip(to: all)
                ctx.translateBy(x: r.minX, y: r.minY); ctx.scaleBy(x: r.width / max(b.width, 1), y: r.height / max(b.height, 1)); ctx.translateBy(x: -b.minX, y: -b.minY)
                ctx.drawPDFPage(page)
            } else {
                guard let img = ImageCache.shared.image(u) else { return nil }
                ctx.draw(img, in: fitted(CGSize(width: img.width, height: img.height)))
            }
            return ctx.makeImage()
        }
    }
}

// MARK: Starting layouts
public extension StageLayoutSpec {
    private static func box(_ c: Content, _ x: Double, _ y: Double, _ w: Double, _ h: Double, _ size: Double, _ color: ProColor = .white, _ a: ProElement.Alignment = .center, font: String = "Helvetica Neue") -> Box {
        var b = Box(c, frame: ProRect(x, y, w, h)); b.size = size; b.color = color; b.alignment = a.rawValue; b.font = font; return b
    }
    private static let soft = ProColor(0.62, 0.62, 0.60), next = ProColor(0.96, 0.78, 0.42), time = ProColor(0.55, 0.86, 0.62)

    /// For the band: the words now, the words after that, and where we are in the song.
    static var currentAndNext: StageLayoutSpec {
        var l = StageLayoutSpec(name: "Now and next")
        l.boxes = [box(.groupName, 60, 36, 700, 84, 54, soft, .left, font: "Helvetica Neue Medium"), box(.slideCount, 760, 36, 400, 84, 54, soft), box(.clock, 1160, 36, 700, 84, 54, time, .right, font: "Helvetica Neue Medium"),
                   box(.currentSlideText, 60, 140, 1800, 540, 130, .white, font: "Helvetica Neue Bold"), box(.nextSlideText, 60, 710, 1800, 230, 74, next), box(.stageMessage, 60, 950, 1800, 110, 72, ProColor(1, 0.45, 0.4), font: "Helvetica Neue Bold")]
        return l
    }
    /// For singers far from the screen: nothing but the words, as large as they fit.
    static var wordsOnly: StageLayoutSpec {
        var l = StageLayoutSpec(name: "Large words")
        l.boxes = [box(.currentSlideText, 40, 30, 1840, 800, 220, .white, font: "Helvetica Neue Bold"), box(.nextSlideText, 40, 850, 1840, 200, 70, next)]
        return l
    }
    /// For a speaker: notes, the slide the audience sees, time and countdowns.
    static var speaker: StageLayoutSpec {
        var l = StageLayoutSpec(name: "Speaker")
        l.boxes = [box(.clock, 60, 40, 560, 170, 140, time, .left, font: "Helvetica Neue Bold"), box(.videoCountdown, 680, 40, 560, 170, 120, next, font: "Helvetica Neue Bold"), box(.slideCount, 1300, 40, 560, 170, 90, soft, .right),
                   box(.currentNotes, 60, 240, 1160, 680, 64, .white, .left), box(.currentSlideImage, 1280, 240, 580, 326, 40), box(.nextSlideImage, 1280, 594, 580, 326, 40), box(.stageMessage, 60, 940, 1800, 120, 76, ProColor(1, 0.45, 0.4), font: "Helvetica Neue Bold")]
        return l
    }
    static var startingLayouts: [StageLayoutSpec] { [currentAndNext, wordsOnly, speaker] }
}
