import AppKit
import Combine
import Core
import ProFormat

/// Everything on air for one audience screen, as a tree of layers. Windows, previews, recording and tests all use this.
@MainActor public final class OutputCompositor {
    public let root: CALayer
    public var screenID: UUID { didSet { if screenID != oldValue { lastLook = nil; stacks.values.forEach { $0.commit([], animated: false, entering: { _ in .init(.cut) }, exiting: { _ in .init(.cut) }) }; refresh(sync: true, animated: false) } } }
    public var isKey = false { didSet { if isKey != oldValue { root.isOpaque = !isKey; refresh(sync: true, animated: false) } } }
    /// Shows this Look instead of the one on air, to judge it before using it.
    public var look: LookSpec? { didSet { if look != oldValue { refresh(sync: true, animated: false) } } }
    private let context: AppContext
    private var stacks: [Plane: LayerStack] = [:]
    /// The announcements bring a picture of their own, which has its place right under their slide.
    /// A video input has two places, under the media and over it.
    private struct Plane: Hashable { var layer: OutputLayer, isMedia = false, isFront = false; init(_ l: OutputLayer, media: Bool = false, front: Bool = false) { layer = l; isMedia = media; isFront = front } }
    /// The newest request per layer; an older one that finishes drawing later is dropped.
    private var requests: [OutputLayer: Int] = [:]
    private var bag: Set<AnyCancellable> = []
    private var lastLook: LookSpec.Screen?
    private var isScheduled = false, clock: Timer?, prepared: String?
    private var size = CGSize.zero, scale = 2.0
    private var sharpen: DispatchWorkItem?
    private static let order: [Plane] = [Plane(.videoInput, media: true), Plane(.media, media: true), Plane(.videoInput, media: true, front: true), Plane(.slide), Plane(.announcements, media: true), Plane(.announcements), Plane(.props), Plane(.timers), Plane(.mask)]

    public init(context: AppContext, screenID: UUID, root: CALayer = CALayer()) {
        self.context = context; self.screenID = screenID; self.root = root
        root.masksToBounds = true; root.isOpaque = true
        for l in Self.order { let s = LayerStack(); stacks[l] = s; root.addSublayer(s.layer) }
        let ws = context.workspace
        // Published values change after the notification, so read them on the next turn of the run loop. Many changes at once become one update.
        Publishers.MergeMany([context.live.objectWillChange.eraseToAnyPublisher(), ws.looks.objectWillChange.eraseToAnyPublisher(), ws.screens.objectWillChange.eraseToAnyPublisher(),
                              ws.props.objectWillChange.eraseToAnyPublisher(), ws.masks.objectWillChange.eraseToAnyPublisher()])
            .sink { [weak self] _ in self?.schedule() }.store(in: &bag)
        // Clocks, and themes edited while they are on air. Fires on whole seconds; costs nothing when nothing changed.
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
        DispatchQueue.main.async { [weak self] in MainActor.assumeIsolated { self?.isScheduled = false; self?.refresh(sync: false, animated: true) } }
    }
    /// `scale` is pixels per point.
    public func resize(to new: CGSize, scale s: Double) {
        guard new != size || s != scale else { return }
        let first = size == .zero
        size = new; scale = s
        CATransaction.begin(); CATransaction.setDisableActions(true)
        for x in stacks.values { x.resize(new, scale: s) }
        CATransaction.commit()
        if first { return }
        // While a window is being dragged the old pictures are stretched; the sharp ones follow when it rests.
        sharpen?.cancel()
        let work = DispatchWorkItem { [weak self] in MainActor.assumeIsolated { self?.sharpenAll(sync: false) } }
        sharpen = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.12, execute: work)
    }
    private func sharpenAll(sync: Bool) {
        let live = LiveValues(context)
        for s in stacks.values { for n in s.shown { (n.node as? SlideNode)?.sharpen(live: live, sync: sync) } }
    }

    /// Brings the picture up to date. Called directly it draws at once; changes on air are drawn in the background.
    public func refresh(animated: Bool = true) { refresh(sync: true, animated: animated); sharpenAll(sync: true) }

    private func refresh(sync: Bool, animated: Bool) {
        guard size.width >= 1, size.height >= 1 else { return }
        let start = CACurrentMediaTime(); defer { RenderStatistics.shared.blocked(CACurrentMediaTime() - start) }
        let live = context.live, ws = context.workspace, wholeLook = self.look ?? context.look, look = wholeLook.screen(screenID), values = LiveValues(context)
        let background = isKey ? CGColor(gray: 0, alpha: 0) : (ws.screens.items.first { $0.id == screenID }?.background ?? .black).cg
        if root.backgroundColor != background { CATransaction.begin(); CATransaction.setDisableActions(true); root.backgroundColor = background; CATransaction.commit() }
        // A change of Look moves everything it affects with the Look's own transition.
        let change = lastLook.flatMap { $0 != look ? wholeLook.transition : nil }
        lastLook = look
        func on(_ l: OutputLayer) -> Bool { look.layers.contains(l) }

        media(.media, on(.media) ? live.media.map { m in (AnyHashable(m.stamp), m.item.settings, Self.fills(m.item), { self.context.mediaSurfaces?.makeLayer(for: m) }) } : nil, change, animated)
        media(.announcements, on(.announcements) ? live.announcementMedia.map { m in (AnyHashable(m.stamp), m.item.settings, Self.fills(m.item), { self.context.mediaSurfaces?.makeLayer(for: m) }) } : nil, change, animated)
        let input: Surface? = on(.videoInput) ? live.videoInput.map { id in (AnyHashable(id), MediaOptions(), true, { self.context.mediaSurfaces?.makeLayer(forInput: id) }) } : nil
        let inFront = live.videoInput.map { context.mediaSurfaces?.isInFront(input: $0) ?? false } ?? false
        media(.videoInput, inFront ? nil : input, change, animated); media(.videoInput, front: true, inFront ? input : nil, change, animated)

        let theme = ThemeSource.shared.slide(look.theme, in: ws)
        for (layer, s) in [(OutputLayer.slide, live.slide), (.announcements, live.announcement)] {
            // The style of a screen is meant for the words of the main slides. Announcements look the way they were made.
            let shown = on(layer) ? s : nil, theme = layer == .slide ? theme : nil, style = layer == .slide ? look.theme : nil
            slides(layer, shown.map { s in
                [Item(id: [AnyHashable(s.stamp), AnyHashable(style)] as [AnyHashable], step: s.buildStep, transition: Core.Transition.own(s.slide) ?? live.slideTransition) { ThemeSource.shared.apply(theme, to: s.slide, fits: s.fits, look: layer == .slide ? live.scriptureLook : nil) }]
            } ?? [], leaving: live.slideTransition, change, values, sync, animated)
        }
        let props = on(.props) ? live.props.compactMap { id in ws.props.items.first { $0.id == id } } : []
        for p in props { propTransitions[p.id] = p.transition }
        slides(.props, props.compactMap { p in ThemeSource.shared.decode(p.slide).map { s in Item(id: AnyHashable(p.id), step: .max, transition: p.transition) { s } } }, leaving: nil, change, values, sync, animated)
        let timer = on(.timers) ? live.shownTimer : nil
        if let timer { timerTransition = timer.transition }
        slides(.timers, timer.map { t in [Item(id: AnyHashable(t.id), step: .max, transition: t.transition) { t.slide }] } ?? [], leaving: timerTransition, change, values, sync, animated)
        let mask = look.mask.flatMap { id in ws.masks.items.first { $0.id == id } }
        slides(.mask, mask.flatMap { m in ThemeSource.shared.decode(m.slide).map { s in [Item(id: AnyHashable(m.id), step: .max, transition: Core.Transition(.cut)) { s }] } } ?? [], leaving: Core.Transition(.cut), change, values, sync, animated)

        // The next slide is drawn ahead, so it appears the moment it is asked for.
        if !sync, on(.slide), let next = live.slide?.next, prepared != next.id + (look.theme?.slideID ?? "") + "\(size)" {
            prepared = next.id + (look.theme?.slideID ?? "") + "\(size)"
            let (size, scale, fits, own) = (size, scale, live.slide?.nextFits ?? false, live.scriptureLook)
            LayerTransitions.later(0.15) { SlideNode.prepare(ThemeSource.shared.apply(theme, to: next, fits: fits, look: own), size: size, scale: scale, live: values) }
        }
    }

    // MARK: Layers of slides
    private struct Item { var id: AnyHashable, step: Int, transition: Core.Transition, slide: () -> ProSlide }
    /// A prop leaves the way it came, also after it was removed from the list.
    private var propTransitions: [UUID: Core.Transition] = [:], timerTransition = Core.Transition()

    private func slides(_ kind: OutputLayer, _ items: [Item], leaving: Core.Transition?, _ change: Core.Transition?, _ values: LiveValues, _ sync: Bool, _ animated: Bool) {
        guard let stack = stacks[Plane(kind)] else { return }
        // Keep what is already there, and correct it in place when only its content changed.
        for i in items {
            guard let n = stack.node(i.id) as? SlideNode else { continue }
            let s = i.slide()
            if n.source != s { n.show(s, step: min(i.step, n.plan?.builds.clicks ?? 0), live: values, sync: sync) } else { n.update(live: values, sync: sync); n.advance(to: min(i.step, n.plan?.builds.clicks ?? 0)) }
        }
        let request = (requests[kind] ?? 0)
        guard items.map(\.id) != stack.shown.map(\.id) else { if pending[kind] != nil { pending[kind] = nil; requests[kind] = request + 1 }; return }
        guard pending[kind] != items.map(\.id) else { return } // already being drawn
        requests[kind] = request + 1
        pending[kind] = items.map(\.id)
        let mine = request + 1
        var nodes: [(id: AnyHashable, node: LayerNode)] = [], missing = 0
        let finish: @MainActor () -> Void = { [weak self] in
            guard let self, self.requests[kind] == mine else { return }
            self.pending[kind] = nil
            stack.commit(nodes, animated: animated, entering: { id in change ?? items.first { $0.id == id }?.transition ?? Core.Transition() },
                         exiting: { id in change ?? leaving ?? (id.base as? UUID).flatMap { self.propTransitions[$0] } ?? Core.Transition() })
        }
        var fresh: [(SlideNode, Item)] = []
        for i in items {
            if let n = stack.node(i.id) { nodes.append((i.id, n)) } else {
                let n = SlideNode(context: context); n.resize(size, scale: scale)
                nodes.append((i.id, n)); fresh.append((n, i)); missing += 1
            }
        }
        if fresh.isEmpty { finish(); return }
        for (n, i) in fresh {
            let s = i.slide(), clicks = BuildSchedule(s).clicks
            n.show(s, step: min(i.step, clicks), live: values, sync: sync) { missing -= 1; if missing == 0 { finish() } }
        }
    }
    private var pending: [OutputLayer: [AnyHashable]] = [:]

    // MARK: Media
    private typealias Surface = (id: AnyHashable, options: MediaOptions, solid: Bool, make: () -> CALayer?)
    private var mediaOptions: [OutputLayer: MediaOptions] = [:]
    private func media(_ kind: OutputLayer, front: Bool = false, _ s: Surface?, _ change: Core.Transition?, _ animated: Bool) {
        guard let stack = stacks[Plane(kind, media: true, front: front)], s?.id != stack.shown.first?.id else { return }
        let old = mediaOptions[kind], usual = context.live.mediaTransition
        func timed(_ seconds: Double?) -> Core.Transition { seconds.map { Core.Transition(usual.kind == .cut ? .dissolve : usual.kind, duration: $0) } ?? usual }
        var nodes: [(id: AnyHashable, node: LayerNode)] = []
        if let s, let l = s.make() {
            let n = MediaNode(l, solid: s.solid); n.resize(size, scale: scale)
            nodes = [(s.id, n)]
        }
        // Without a picture yet, the next update tries again.
        if nodes.isEmpty, stack.shown.isEmpty { return }
        mediaOptions[kind] = s?.options
        stack.commit(nodes, animated: animated, entering: { _ in change ?? timed(s?.options.fadeIn) }, exiting: { _ in change ?? timed(old?.fadeOut) })
    }
    private static func fills(_ i: MediaItem) -> Bool { i.kind == .video && i.scaling != .fit }
}

/// Themes and stored slides, decoded once and kept until their source changes.
@MainActor final class ThemeSource {
    static let shared = ThemeSource()
    private var themes: [String: (stamp: Date?, theme: ProTheme?)] = [:]
    private var decoded: [Data: ProSlide] = [:]
    private struct Pair { let slide: ProSlide, theme: ProSlide, fits: Bool, isLook: Bool, result: ProSlide }
    private var applied: [Pair] = []

    func slide(_ ref: ThemeReference?, in ws: Workspace) -> ProSlide? {
        guard let ref else { return nil }
        let url = ws.themesURL.appendingPathComponent(ref.theme).appendingPathComponent("Theme")
        let stamp = (try? FileManager.default.attributesOfItem(atPath: url.path))?[.modificationDate] as? Date
        if themes[url.path] == nil || themes[url.path]?.stamp != stamp { themes[url.path] = (stamp, ws.theme(ref.theme)) }
        return themes[url.path]?.theme?.slides.first { $0.id == ref.slideID }?.slide
    }
    /// `look`: what verses wear instead of the style of the screen.
    func apply(_ theme: ProSlide?, to slide: ProSlide, fits: Bool = false, look: ProSlide? = nil) -> ProSlide {
        let isLook = fits && look != nil
        guard let theme = isLook ? look : theme else { return slide }
        if let hit = applied.last(where: { $0.slide.raw == slide.raw && $0.theme.raw == theme.raw && $0.fits == fits && $0.isLook == isLook }) { return hit.result }
        var r = isLook ? Theming.scripture(theme, to: slide) : fits ? Theming.fit(theme, to: slide) : Theming.apply(theme, to: slide)
        // The style changes how a slide looks, not how many clicks it takes: its own builds stay.
        let own = Dictionary(slide.elements.map { ($0.id, $0) }, uniquingKeysWith: { a, _ in a })
        if r.elements.contains(where: { e in own[e.id].map { $0.raw.values(2) != e.raw.values(2) || $0.raw.values(3) != e.raw.values(3) } ?? false }) {
            r.elements = r.elements.map { e in guard let o = own[e.id] else { return e }; var e = e; e.raw.set(2, o.raw.values(2).last); e.raw.set(3, o.raw.values(3).last); return e }
        }
        applied.append(Pair(slide: slide, theme: theme, fits: fits, isLook: isLook, result: r))
        if applied.count > 24 { applied.removeFirst(8) }
        return r
    }
    func decode(_ d: Data) -> ProSlide? {
        if let hit = decoded[d] { return hit }
        guard let s = (try? WireMessage(data: d)).map(ProSlide.init(raw:)) else { return nil }
        if decoded.count > 64 { decoded.removeAll() }
        decoded[d] = s
        return s
    }
}
