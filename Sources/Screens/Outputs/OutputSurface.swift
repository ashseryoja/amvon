import AppKit
import CoreImage
import Core
import ProFormat
import Render

/// What one output shows: its part of the screen, bent to the wall, corrected in colour and blended with its neighbours.
/// A plain layer tree, so windows, delayed outputs and tests share it.
@MainActor final class OutputSurface {
    let root = CALayer()
    private let pinned = CALayer(), crop = CALayer(), edges = CALayer(), pattern = CALayer()
    private(set) var picture: any ScreenPicture
    private let context: AppContext
    private(set) var item: OutputPlan.Item
    private var size = CGSize.zero, scale = 1.0
    private var shownPattern: (TestPattern, ProSize, String)?

    init(context: AppContext, item: OutputPlan.Item) {
        self.context = context; self.item = item
        picture = makePicture(context, item.key.screen)
        for l in [root, pinned, crop, edges, pattern] { l.anchorPoint = .zero; l.actions = Self.still }
        root.masksToBounds = true; crop.masksToBounds = true
        pattern.contentsGravity = .resize; pattern.isHidden = true
        picture.root.anchorPoint = .zero; picture.root.actions = Self.still
        crop.sublayers = [picture.root, pattern, edges]
        pinned.addSublayer(crop); root.addSublayer(pinned)
    }
    static let still: [String: CAAction] = Dictionary(uniqueKeysWithValues: ["position", "bounds", "contents", "hidden", "transform", "sublayers", "backgroundColor", "filters", "onOrderIn", "onOrderOut"].map { ($0, NSNull()) })
    /// Colour filters are drawn by this process instead of the window server, so views ask before turning them on.
    var needsFilters: Bool { item.target.alphaKey || !Geometry.filters(item.target).isEmpty }

    func update(_ new: OutputPlan.Item) { guard new != item else { return }; item = new; arrange(); picture.refresh(animated: false) }
    /// `size` in points, `scale` in pixels per point.
    func resize(to s: CGSize, scale k: Double) {
        guard s != size || k != scale else { return }
        size = s; scale = k
        arrange()
    }
    func show(_ p: TestPattern?) {
        CATransaction.begin(); CATransaction.setDisableActions(true); defer { CATransaction.commit() }
        guard let p else { pattern.isHidden = true; pattern.contents = nil; shownPattern = nil; return }
        if shownPattern.map({ $0.0 == p && $0.1 == item.size && $0.2 == item.title }) != true { pattern.contents = p.image(item.size, name: item.title); shownPattern = (p, item.size, item.title) }
        pattern.isHidden = false
    }
    private func arrange() {
        guard size.width >= 1, size.height >= 1 else { return }
        CATransaction.begin(); CATransaction.setDisableActions(true); defer { CATransaction.commit() }
        let t = item.target, box = Geometry.fit(item.aspect, in: size)
        root.bounds = CGRect(origin: .zero, size: size)
        pinned.bounds = CGRect(origin: .zero, size: box.size); pinned.position = box.origin
        // An offset of 0.1 moves a corner by a tenth of the picture.
        pinned.transform = t.cornersEnabled ? Geometry.cornerPin(t.corners, size: box.size) : CATransform3DIdentity
        pinned.allowsEdgeAntialiasing = t.cornersEnabled
        crop.bounds = pinned.bounds
        // The whole screen is laid out behind the crop and moved so that this output's part shows.
        let r = item.region, full = CGSize(width: box.width / max(r.width, 0.01), height: box.height / max(r.height, 0.01))
        let origin = CGPoint(x: -r.minX * full.width, y: -(1 - r.maxY) * full.height)
        picture.root.bounds = CGRect(origin: .zero, size: full); picture.root.position = origin
        pattern.bounds = picture.root.bounds; pattern.position = origin
        picture.isKey = t.alphaKey || t.isSeeThrough
        root.backgroundColor = t.isSeeThrough ? nil : .black; root.isOpaque = !t.isSeeThrough
        picture.resize(to: full, scale: scale)
        crop.backgroundColor = t.alphaKey || t.isSeeThrough ? nil : .black
        crop.filters = Geometry.filters(t).isEmpty ? nil : Geometry.filters(t)
        edges.bounds = crop.bounds
        edges.sublayers = [Geometry.ramp(item.blend.left, box.size, onLeft: true), Geometry.ramp(item.blend.right, box.size, onLeft: false)].compactMap { $0 }
    }
}
