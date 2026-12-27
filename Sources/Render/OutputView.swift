import AppKit
import SwiftUI
import Combine
import Core
import ProFormat

/// Composites everything on air for one audience screen. Real outputs and on-screen previews use the same view.
@MainActor public final class OutputView: NSView {
    let context: AppContext
    public var screenID: UUID { didSet { signatures = [:]; refresh() } }
    private var stacks: [OutputLayer: CALayer] = [:]
    private var signatures: [OutputLayer: AnyHashable] = [:]
    private var bag: Set<AnyCancellable> = []
    private static let order: [OutputLayer] = [.videoInput, .media, .slide, .announcements, .props, .messages, .mask]

    public init(context: AppContext, screenID: UUID) {
        self.context = context; self.screenID = screenID
        super.init(frame: CGRect(x: 0, y: 0, width: 320, height: 180))
        wantsLayer = true
        layer?.masksToBounds = true
        for l in Self.order { let c = CALayer(); c.masksToBounds = true; stacks[l] = c; layer?.addSublayer(c) }
        let ws = context.workspace
        // Published values change after the notification, so read them on the next turn of the run loop.
        Publishers.MergeMany([context.live.objectWillChange.eraseToAnyPublisher(), ws.looks.objectWillChange.eraseToAnyPublisher(), ws.screens.objectWillChange.eraseToAnyPublisher(),
                              ws.props.objectWillChange.eraseToAnyPublisher(), ws.messages.objectWillChange.eraseToAnyPublisher(), ws.masks.objectWillChange.eraseToAnyPublisher()])
            .receive(on: DispatchQueue.main).sink { [weak self] _ in self?.refresh() }.store(in: &bag)
        refresh()
    }
    required init?(coder: NSCoder) { fatalError("not used") }
    public override func layout() {
        super.layout()
        CATransaction.begin(); CATransaction.setDisableActions(true)
        for c in stacks.values { c.frame = bounds; c.sublayers?.forEach { $0.frame = bounds } }
        CATransaction.commit()
        signatures[.slide] = nil; signatures[.props] = nil; signatures[.messages] = nil; signatures[.announcements] = nil; signatures[.mask] = nil
        refresh(animated: false)
    }
    private var pixels: CGSize { let s = window?.backingScaleFactor ?? 2; return CGSize(width: max(2, bounds.width * s), height: max(2, bounds.height * s)) }

    public func refresh(animated: Bool = true) {
        let live = context.live, ws = context.workspace, look = context.look.screen(screenID)
        layer?.backgroundColor = (ws.screens.items.first { $0.id == screenID }?.background ?? .black).cg
        func on(_ l: OutputLayer) -> Bool { look.layers.contains(l) }
        let live_ = LiveValues(context)

        update(.media, on(.media) ? live.media?.stamp : nil, live.mediaTransition, animated) { live.media.flatMap { context.mediaSurfaces?.makeLayer(for: $0) } }
        update(.videoInput, on(.videoInput) ? live.videoInput : nil, live.mediaTransition, animated) { live.videoInput.flatMap { context.mediaSurfaces?.makeLayer(forInput: $0) } }
        for (kind, s) in [(OutputLayer.slide, live.slide), (.announcements, live.announcement)] {
            let shown = on(kind) ? s : nil
            let key: AnyHashable? = shown.map { [AnyHashable($0.stamp), AnyHashable(look.theme), AnyHashable(live_.signature($0.slide))] as [AnyHashable] }
            update(kind, key, live.slideTransition, animated) { shown.flatMap { picture([Theming.apply(ws.themeSlide(look.theme), to: $0.slide)], live_) } }
        }
        let props = on(.props) ? live.props.compactMap { id in ws.props.items.first { $0.id == id } } : []
        let slides = props.compactMap { (try? WireMessage(data: $0.slide)).map(ProSlide.init(raw:)) }
        update(.props, props.isEmpty ? nil : [AnyHashable(props), AnyHashable(slides.map(live_.signature))] as [AnyHashable], props.last?.transition ?? Core.Transition(), animated) { picture(slides, live_) }
        let messages = on(.messages) ? live.messages.compactMap { live_.slide(for: $0) } : []
        update(.messages, messages.isEmpty ? nil : AnyHashable(messages.map { $0.raw.encoded() }), Core.Transition(), animated) { picture(messages, live_) }
        let mask = look.mask.flatMap { id in ws.masks.items.first { $0.id == id } }
        update(.mask, mask, Core.Transition(.cut), false) { mask.flatMap { try? WireMessage(data: $0.slide) }.flatMap { picture([ProSlide(raw: $0)], live_) } }
    }
    private func picture(_ slides: [ProSlide], _ live: LiveValues) -> CALayer? {
        var r = SlideRenderer(); r.liveText = live.text; r.isVisible = live.isVisible
        r.image = { [context] m in ImageCache.shared.image(context.resolve(m.url)) }
        let box = CALayer()
        for s in slides { guard let img = r.image(s, pixels: pixels) else { continue }; let l = CALayer(); l.contents = img; l.contentsGravity = .resizeAspect; l.frame = bounds; box.addSublayer(l) }
        return box
    }
    private func update(_ kind: OutputLayer, _ key: AnyHashable?, _ t: Core.Transition, _ animated: Bool, make: () -> CALayer?) {
        guard signatures[kind] != key, let stack = stacks[kind] else { return }
        signatures[kind] = key
        let old = stack.sublayers ?? []
        let new = key == nil ? nil : make()
        CATransaction.begin(); CATransaction.setDisableActions(true)
        if let new { new.frame = bounds; stack.addSublayer(new) }
        CATransaction.commit()
        guard animated, t.kind != .cut, t.duration > 0 else { old.forEach { $0.removeFromSuperlayer() }; return }
        CATransaction.begin()
        CATransaction.setCompletionBlock { old.forEach { $0.removeFromSuperlayer() } }
        if let new { LayerTransitions.run(t, on: new, entering: true, in: bounds) }
        for o in old { LayerTransitions.run(t, on: o, entering: false, in: bounds) }
        CATransaction.commit()
    }
}

enum LayerTransitions {
    static func run(_ t: Core.Transition, on l: CALayer, entering: Bool, in b: CGRect) {
        func add(_ key: String, _ from: Any, _ to: Any, start: Double = 0, length: Double = 1) {
            let a = CABasicAnimation(keyPath: key); a.fromValue = from; a.toValue = to
            a.duration = t.duration * length; a.beginTime = l.convertTime(CACurrentMediaTime(), from: nil) + t.duration * start
            a.fillMode = .both; a.isRemovedOnCompletion = entering && start == 0; a.timingFunction = CAMediaTimingFunction(name: .easeInEaseOut)
            l.add(a, forKey: key)
        }
        func slide(_ dx: Double, _ dy: Double) {
            add("transform.translation.x", entering ? dx * b.width : 0, entering ? 0 : -dx * b.width); add("transform.translation.y", entering ? dy * b.height : 0, entering ? 0 : -dy * b.height)
        }
        switch t.kind {
        case .cut: break
        case .dissolve, .wipe: add("opacity", entering ? 0 : 1, entering ? 1 : 0)
        case .fadeThroughBlack: add("opacity", entering ? 0 : 1, entering ? 1 : 0, start: entering ? 0.5 : 0, length: 0.5)
        case .slideLeft: slide(1, 0); case .slideRight: slide(-1, 0); case .slideUp: slide(0, -1); case .slideDown: slide(0, 1)
        case .zoom: add("opacity", entering ? 0 : 1, entering ? 1 : 0); add("transform.scale", entering ? 0.8 : 1, entering ? 1 : 1.2)
        }
    }
}

/// Values that change while on air, read from LiveState.
@MainActor public struct LiveValues {
    let context: AppContext
    public init(_ c: AppContext) { context = c }
    public func text(_ e: ProElement) -> NSAttributedString? {
        guard let link = e.raw.messages(6).first(where: { $0.fields.first?.number != 9 }), let s = string(link) else { return nil }
        let base = RichText.parse(e.rtf)
        return NSAttributedString(string: s, attributes: base.length > 0 ? base.attributes(at: 0, effectiveRange: nil) : RichText.attributes(font: "Helvetica Neue", size: 80, color: .white))
    }
    public func string(_ link: WireMessage) -> String? {
        let live = context.live
        guard let f = link.fields.first else { return nil }
        let m = link.message(f.number)
        switch f.number {
        case 3:
            let id = m?.message(1)?.string(1) ?? "", name = m?.string(2)
            return context.workspace.timers.items.first { $0.id.uuidString.caseInsensitiveCompare(id) == .orderedSame || $0.name == name }.flatMap { live.timerText[$0.id] } ?? ""
        case 4: return Self.clock.string(from: Date())
        case 10:
            let s = m?.int(1) == 1 ? live.slide?.next : live.slide?.slide
            return m?.int(2) == 1 ? RichText.parse(s?.notesRTF).string : s?.elements.map(RichText.plain).filter { !$0.isEmpty }.joined(separator: "\n") ?? ""
        case 11: return live.stageMessage
        case 12: return live.videoRemaining.map(Self.duration) ?? ""
        case 23: return live.audioRemaining.map(Self.duration) ?? ""
        case 15: return live.slide?.groupName ?? ""
        case 17: return RichText.parse(live.slide?.slide.notesRTF).string
        case 22:
            guard let s = live.slide else { return "" }
            return switch m?.int(1) ?? 0 { case 1: "\(s.total - s.index - 1)"; case 2: "\(s.total)"; default: "\(s.index + 1)" }
        case 24: return live.slide?.document?.deletingPathExtension().lastPathComponent ?? ""
        case 33: return live.timecode
        default: return nil
        }
    }
    public func isVisible(_ e: ProElement) -> Bool { !e.isHidden }
    /// Changes whenever the slide has to be drawn again.
    public func signature(_ s: ProSlide) -> [String] { s.elements.compactMap { e in e.raw.has(6) ? text(e)?.string : nil } }
    public func slide(for m: LiveMessage) -> ProSlide? {
        guard let spec = context.workspace.messages.items.first(where: { $0.id == m.id }) else { return nil }
        var text = spec.template
        for (k, v) in m.tokens { text = text.replacingOccurrences(of: "{\(k)}", with: v) }
        for (id, v) in context.live.timerText { text = text.replacingOccurrences(of: "{timer:\(id.uuidString)}", with: v) }
        text = text.replacingOccurrences(of: "{clock}", with: Self.clock.string(from: Date()))
        var slide = ProSlide(size: ProSize(1920, 1080))
        let rtf = NSAttributedString(string: text, attributes: RichText.attributes(font: "Helvetica Neue Medium", size: 54, color: .white)).rtfData
        var e = ProElement(name: "Message", frame: ProRect(0, 940, 1920, 110), rtf: rtf)
        e.fillEnabled = true; e.fillColor = ProColor(0.07, 0.09, 0.13, 0.88); e.textScaling = .fontDown
        slide.elements = [e]
        return Theming.apply(context.workspace.themeSlide(spec.themeSlide), to: slide)
    }
    static let clock: DateFormatter = { let f = DateFormatter(); f.timeStyle = .short; return f }()
    public static func duration(_ s: Double) -> String {
        let t = Int(abs(s).rounded(.up)), sign = s < 0 ? "-" : ""
        return t >= 3600 ? String(format: "%@%d:%02d:%02d", sign, t / 3600, t / 60 % 60, t % 60) : String(format: "%@%d:%02d", sign, t / 60, t % 60)
    }
}

public struct OutputPreview: NSViewRepresentable {
    let context: AppContext, screenID: UUID
    public init(_ context: AppContext, screenID: UUID) { self.context = context; self.screenID = screenID }
    public func makeNSView(context c: Context) -> OutputView { OutputView(context: context, screenID: screenID) }
    public func updateNSView(_ v: OutputView, context c: Context) { if v.screenID != screenID { v.screenID = screenID } }
}

/// A slide thumbnail, drawn off the main thread and kept until the slide changes.
public struct SlideThumbnail: View {
    let slide: ProSlide, width: Double
    @State private var image: CGImage?
    public init(_ slide: ProSlide, width: Double) { self.slide = slide; self.width = width }
    public var body: some View {
        ZStack { Color.black; if let image { Image(decorative: image, scale: 2).resizable() } }
            .aspectRatio(slide.size.width / max(slide.size.height, 1), contentMode: .fit)
            .task(id: Key(raw: slide.raw, width: width)) {
                let s = slide, w = width * 2
                let r = await Task.detached(priority: .userInitiated) { SlideRenderer().image(s, pixels: CGSize(width: w, height: w * s.size.height / max(s.size.width, 1))) }.value
                if !Task.isCancelled { image = r }
            }
    }
    private struct Key: Equatable { let raw: WireMessage; let width: Double }
}
