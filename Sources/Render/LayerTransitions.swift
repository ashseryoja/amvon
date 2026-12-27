import AppKit
import Core

/// Something shown in an output layer. Arriving animates `inner`, leaving animates `outer`: when a transition is cut short,
/// the picture carries on from exactly where it was instead of jumping.
@MainActor class LayerNode {
    let outer = CALayer(), inner = CALayer()
    /// Covers everything below it, so a dissolve can keep the lower picture solid instead of dipping to black halfway.
    var isOpaque: Bool { false }
    private(set) var size = CGSize.zero

    init() {
        for l in [outer, inner] { l.anchorPoint = .zero; l.actions = noActions }
        outer.addSublayer(inner)
    }
    /// `scale` is pixels per point.
    func resize(_ size: CGSize, scale: Double) {
        self.size = size
        outer.bounds = CGRect(origin: .zero, size: size); inner.bounds = outer.bounds
    }
    /// Seconds an extra animation inside the node still needs after its transition.
    func willLeave() {}
}

/// Switches off the animations Core Animation adds by itself when a property changes.
let noActions: [String: CAAction] = Dictionary(uniqueKeysWithValues: ["position", "bounds", "contents", "opacity", "hidden", "transform", "sublayers", "backgroundColor", "onOrderIn", "onOrderOut", "mask", "filters", "contentsRect", "sublayerTransform", "colors", "locations", "path"].map { ($0, NSNull()) })

@MainActor enum LayerTransitions {
    /// Width of the soft edge of a wipe, as a part of the width.
    static let softness = 0.06

    /// Animates a layer in. The layer's own values already describe the end, so nothing has to be cleaned up except a wipe's mask.
    static func enter(_ l: CALayer, _ t: Core.Transition, size: CGSize, travel: CGSize? = nil, after delay: Double = 0) {
        guard !t.isInstant else { if delay > 0 { hold(l, "opacity", 0, for: delay) }; return }
        let a = Animator(layer: l, duration: t.length, delay: delay, leaving: false), way = travel ?? size
        switch t.kind {
        case .cut: break
        case .dissolve: a.add("opacity", 0, 1)
        case .fadeThroughBlack: a.add("opacity", 0, 1, start: 0.5, length: 0.5)
        case .slideLeft: a.add("transform.translation.x", way.width, 0)
        case .slideRight: a.add("transform.translation.x", -way.width, 0)
        case .slideUp: a.add("transform.translation.y", -way.height, 0)
        case .slideDown: a.add("transform.translation.y", way.height, 0)
        case .zoom: a.add("opacity", 0, 1); a.scale(from: 0.8, to: 1, size)
        case .wipe:
            let mask = wipeMask(size, arriving: true)
            l.mask = mask
            Animator(layer: mask, duration: t.length, delay: delay, leaving: false).add("position.x", -size.width * (1 + softness), 0)
            // A mask costs an extra pass on every frame, so it goes as soon as it has done its work.
            later(delay + t.length) { if l.mask === mask { l.mask = nil } }
        }
        if delay > 0, t.kind != .dissolve, t.kind != .zoom, t.kind != .fadeThroughBlack { hold(l, "opacity", 0, for: delay) }
    }
    /// Animates a layer out and leaves it invisible.
    static func exit(_ l: CALayer, _ t: Core.Transition, size: CGSize, travel: CGSize? = nil, after delay: Double = 0, keepsSolid: Bool = false) {
        let total = delay + t.length
        l.opacity = 0
        guard total > 0 else { return }
        let a = Animator(layer: l, duration: t.length, delay: delay, leaving: true), way = travel ?? size
        var fades = false
        switch t.isInstant || keepsSolid ? .cut : t.kind {
        case .cut: break
        case .dissolve: a.add("opacity", 1, 0); fades = true
        case .fadeThroughBlack: a.add("opacity", 1, 0, length: 0.5); fades = true
        case .slideLeft: a.add("transform.translation.x", 0, -way.width)
        case .slideRight: a.add("transform.translation.x", 0, way.width)
        case .slideUp: a.add("transform.translation.y", 0, way.height)
        case .slideDown: a.add("transform.translation.y", 0, -way.height)
        case .zoom: a.add("opacity", 1, 0); a.scale(from: 1, to: 1.2, size); fades = true
        case .wipe:
            let mask = wipeMask(size, arriving: false)
            l.mask = mask
            Animator(layer: mask, duration: t.length, delay: delay, leaving: true).add("position.x", -size.width * softness, size.width)
        }
        if !fades { hold(l, "opacity", 1, for: total) }
    }

    /// Runs on the main thread `seconds` from now, whether or not anything is being drawn.
    static func later(_ seconds: Double, _ body: @escaping @MainActor () -> Void) {
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds) { MainActor.assumeIsolated(body) }
    }
    private static func hold(_ l: CALayer, _ key: String, _ value: Double, for seconds: Double) {
        let a = CABasicAnimation(keyPath: key); a.fromValue = value; a.toValue = value; a.duration = seconds
        // An explicit start, so there is no single frame before the animation counts.
        a.beginTime = l.convertTime(CACurrentMediaTime(), from: nil); a.fillMode = .backwards
        l.add(a, forKey: "hold." + key)
    }
    /// Solid on one side of a soft edge. Its layer slides across the picture.
    private static func wipeMask(_ size: CGSize, arriving: Bool) -> CALayer {
        let m = CAGradientLayer(); m.actions = noActions; m.anchorPoint = .zero
        let solid = CGColor(gray: 0, alpha: 1), clear = CGColor(gray: 0, alpha: 0), soft = softness / (1 + softness)
        m.bounds = CGRect(x: 0, y: 0, width: size.width * (1 + softness), height: size.height)
        m.startPoint = CGPoint(x: 0, y: 0.5); m.endPoint = CGPoint(x: 1, y: 0.5)
        m.colors = arriving ? [solid, solid, clear] : [clear, solid, solid]
        m.locations = arriving ? [0, NSNumber(value: 1 - soft), 1] : [0, NSNumber(value: soft), 1]
        m.position = arriving ? .zero : CGPoint(x: size.width, y: 0)
        return m
    }
    private struct Animator {
        let layer: CALayer, duration: Double, delay: Double, leaving: Bool
        func add(_ key: String, _ from: Any, _ to: Any, start: Double = 0, length: Double = 1) {
            let a = CABasicAnimation(keyPath: key); a.fromValue = from; a.toValue = to
            a.duration = duration * length; a.beginTime = layer.convertTime(CACurrentMediaTime(), from: nil) + delay + duration * start
            a.fillMode = .both; a.isRemovedOnCompletion = !leaving
            a.timingFunction = CAMediaTimingFunction(name: .easeInEaseOut)
            layer.add(a, forKey: (leaving ? "out." : "in.") + key)
        }
        /// Scales about the centre, although layers here are anchored at their corner.
        func scale(from: Double, to: Double, _ size: CGSize) {
            func m(_ k: Double) -> NSValue { NSValue(caTransform3D: CATransform3DScale(CATransform3DMakeTranslation(size.width * (1 - k) / 2, size.height * (1 - k) / 2, 0), k, k, 1)) }
            add("transform", m(from), m(to))
        }
    }
}

/// The nodes of one output layer, bottom to top. Everything that changes at once appears in the same frame.
@MainActor final class LayerStack {
    let layer = CALayer()
    private(set) var shown: [(id: AnyHashable, node: LayerNode)] = []
    private(set) var leaving: [LayerNode] = []

    init() { layer.actions = noActions; layer.anchorPoint = .zero; layer.masksToBounds = true }
    func node(_ id: AnyHashable) -> LayerNode? { shown.first { $0.id == id }?.node }

    func commit(_ wanted: [(id: AnyHashable, node: LayerNode)], animated: Bool, entering: (AnyHashable) -> Core.Transition, exiting: (AnyHashable) -> Core.Transition) {
        CATransaction.begin(); CATransaction.setDisableActions(true); defer { CATransaction.commit() }
        let old = shown, gone = old.filter { o in !wanted.contains { $0.id == o.id } }, new = wanted.filter { w in !old.contains { $0.id == w.id } }
        shown = wanted
        // One picture replacing another dissolves exactly: whichever of the two is solid stays solid underneath the change.
        let swap = gone.count == 1 && new.count == 1 ? (from: gone[0].node, to: new[0].node) : nil
        let below = swap.map { $0.from.isOpaque && !$0.to.isOpaque && entering(new[0].id).kind == .dissolve } ?? false
        for (i, w) in wanted.enumerated() where new.contains(where: { $0.id == w.id }) {
            if below, let swap { layer.insertSublayer(w.node.outer, below: swap.from.outer) }
            else if let above = wanted[(i + 1)...].first(where: { n in old.contains { $0.id == n.id } }) { layer.insertSublayer(w.node.outer, below: above.node.outer) }
            else { layer.addSublayer(w.node.outer) }
            let t = entering(w.id)
            if animated, !t.isInstant, !below { LayerTransitions.enter(w.node.inner, t, size: w.node.size) }
        }
        for g in gone {
            let t = swap == nil ? exiting(g.id) : entering(new[0].id)
            guard animated, !t.isInstant else { g.node.outer.removeFromSuperlayer(); continue }
            LayerTransitions.exit(g.node.outer, t, size: g.node.size, keepsSolid: t.kind == .dissolve && swap?.to.isOpaque == true)
            leaving.append(g.node)
            LayerTransitions.later(t.length + 0.05) { [weak self] in self?.remove(g.node) }
        }
        // Someone skipping through slides quickly must not pile up full-screen layers.
        while leaving.count > 6 { remove(leaving[0]) }
    }
    private func remove(_ n: LayerNode) { n.outer.removeFromSuperlayer(); leaving.removeAll { $0 === n } }
    func resize(_ size: CGSize, scale: Double) {
        layer.bounds = CGRect(origin: .zero, size: size)
        for n in shown.map(\.node) + leaving { n.resize(size, scale: scale) }
    }
}
