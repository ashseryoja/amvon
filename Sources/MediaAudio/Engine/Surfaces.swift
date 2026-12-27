import AppKit
@preconcurrency import AVFoundation
import CoreImage
import CoreImage.CIFilterBuiltins
import Core
import ProFormat

/// One picture on one output. Contents arrive from the shared feed, so every output shows the same frame.
final class MediaLayer: CALayer {
    private let backdrop = CALayer(), picture = CALayer()
    override init() {
        super.init()
        masksToBounds = true
        backdrop.contentsGravity = .resizeAspectFill; backdrop.masksToBounds = true; picture.masksToBounds = true
        addSublayer(backdrop); addSublayer(picture)
    }
    override init(layer: Any) { super.init(layer: layer) }
    required init?(coder: NSCoder) { fatalError("not used") }
    override func layoutSublayers() {
        super.layoutSublayers()
        CATransaction.begin(); CATransaction.setDisableActions(true)
        for l in [backdrop, picture] { l.bounds = CGRect(origin: .zero, size: bounds.size); l.position = CGPoint(x: bounds.midX, y: bounds.midY) }
        CATransaction.commit()
    }
    func show(_ s: SurfaceFeed.Shown) {
        CATransaction.begin(); CATransaction.setDisableActions(true)
        picture.contents = s.contents; backdrop.contents = s.backdrop
        picture.contentsGravity = switch s.scaling { case .fit, .fitWithBlur: .resizeAspect; case .fill: .resizeAspectFill; case .stretch: .resize }
        let flip = CATransform3DMakeScale(s.flipX ? -1 : 1, s.flipY ? -1 : 1, 1)
        picture.transform = flip; backdrop.transform = flip
        CATransaction.commit()
    }
    var isEmpty: Bool { picture.contents == nil }
}

/// The picture of one live item: takes raw frames, applies the item's settings once, and hands the result to every output.
@MainActor final class SurfaceFeed {
    struct Shown { var contents: Any?; var backdrop: Any?; var scaling: MediaScaling; var flipX: Bool, flipY: Bool }
    enum Frame { case still(CGImage), buffer(CVPixelBuffer), blend(CVPixelBuffer, CVPixelBuffer, Double) }
    /// How the camera held the file, and its size with square pixels when that differs from the stored one.
    var orientation = CGImagePropertyOrientation.up { didSet { if orientation != oldValue { redraw() } } }
    var displaySize: CGSize?
    private(set) var item: MediaItem
    private(set) var shown: Shown?
    private let layers = NSHashTable<MediaLayer>.weakObjects()
    private var last: Frame?, queued: Frame?
    private var busy = false
    private var held: [AnyObject] = []
    var onFirstFrame: (() -> Void)?

    init(_ i: MediaItem) { item = i }
    /// `holding` keeps the previous picture until the first frame is there, so a cut never flashes to black.
    func makeLayer(holding previous: Shown? = nil) -> MediaLayer {
        let l = MediaLayer()
        if let s = shown ?? previous { l.show(s) }
        layers.add(l)
        return l
    }
    func update(_ i: MediaItem) {
        let old = item; item = i
        if old.scaling != i.scaling || old.settings.effects != i.settings.effects { redraw() }
        else if old.settings.flipHorizontal != i.settings.flipHorizontal || old.settings.flipVertical != i.settings.flipVertical, let s = shown { publish(s.contents, s.backdrop) }
    }
    func redraw() { if let last { push(last) } }
    func push(_ f: Frame) {
        last = f
        let effects = item.settings.effects, wantsBackdrop = item.scaling == .fitWithBlur
        if effects.isNeutral, !wantsBackdrop, orientation == .up {
            switch f {
            case .still(let i): publish(i, nil); return
            case .buffer(let b) where !hasOddPixels(b): hold(b); publish(CVPixelBufferGetIOSurface(b)?.takeUnretainedValue(), nil); return
            default: break
            }
        }
        // Drawing happens off the main thread. If it falls behind, only the newest frame waits.
        guard !busy else { queued = f; return }
        busy = true
        let job = PictureRenderer.Job(frame: f, effects: effects, orientation: orientation, size: displaySize, backdrop: wantsBackdrop)
        PictureRenderer.shared.queue.async { [weak self] in
            let r = PictureRenderer.shared.render(job)
            nonisolated(unsafe) let done = r
            DispatchQueue.main.async { MainActor.assumeIsolated { self?.finished(done) } }
        }
    }
    private func finished(_ r: (picture: CVPixelBuffer?, backdrop: CVPixelBuffer?)) {
        busy = false
        if let p = r.picture { hold(p); if let b = r.backdrop { hold(b) }; publish(CVPixelBufferGetIOSurface(p)?.takeUnretainedValue(), r.backdrop.flatMap { CVPixelBufferGetIOSurface($0)?.takeUnretainedValue() }) }
        if let q = queued { queued = nil; push(q) }
    }
    private func hasOddPixels(_ b: CVPixelBuffer) -> Bool {
        guard let d = displaySize, d.width > 0, d.height > 0 else { return false }
        return abs(Double(CVPixelBufferGetWidth(b)) / Double(CVPixelBufferGetHeight(b)) / (d.width / d.height) - 1) > 0.01
    }
    /// Buffers return to their pool when released; keep the last few while the window server may still read them.
    private func hold(_ b: AnyObject) { held.append(b); if held.count > 6 { held.removeFirst() } }
    private func publish(_ contents: Any?, _ backdrop: Any?) {
        let o = item.settings, first = shown == nil
        let s = Shown(contents: contents, backdrop: backdrop, scaling: item.scaling, flipX: o.flipHorizontal, flipY: o.flipVertical)
        shown = s
        layers.allObjects.forEach { $0.show(s) }
        if first { onFirstFrame?(); onFirstFrame = nil }
    }
}

/// Core Image work for frames: effects, orientation, loop dissolves and blurred surrounds.
final class PictureRenderer: @unchecked Sendable {
    struct Job: @unchecked Sendable { var frame: SurfaceFeed.Frame; var effects = MediaEffects(); var orientation = CGImagePropertyOrientation.up; var size: CGSize?; var backdrop = false }
    static let shared = PictureRenderer()
    let queue = DispatchQueue(label: "amvon.media.render", qos: .userInteractive)
    private let context: CIContext
    private var pools: [String: CVPixelBufferPool] = [:]
    static let sRGB = CGColorSpace(name: CGColorSpace.sRGB)!
    init() { context = MTLCreateSystemDefaultDevice().map { CIContext(mtlDevice: $0, options: [.cacheIntermediates: false]) } ?? CIContext(options: [.cacheIntermediates: false]) }

    func render(_ job: Job) -> (picture: CVPixelBuffer?, backdrop: CVPixelBuffer?) {
        var image: CIImage
        switch job.frame {
        case .still(let i): image = CIImage(cgImage: i)
        case .buffer(let b): image = CIImage(cvPixelBuffer: b)
        case .blend(let a, let b, let t):
            let f = CIFilter.dissolveTransition(); f.inputImage = CIImage(cvPixelBuffer: a); f.targetImage = CIImage(cvPixelBuffer: b); f.time = Float(t)
            image = f.outputImage ?? CIImage(cvPixelBuffer: b)
        }
        // The size belongs to the picture as stored, so square the pixels before turning it.
        if let s = job.size, s.width > 0, s.height > 0, image.extent.height > 0, abs(image.extent.width / image.extent.height / (s.width / s.height) - 1) > 0.01 {
            image = image.transformed(by: CGAffineTransform(scaleX: s.width / s.height * image.extent.height / image.extent.width, y: 1))
        }
        image = image.oriented(job.orientation)
        image = image.transformed(by: CGAffineTransform(translationX: -image.extent.minX, y: -image.extent.minY))
        image = Self.apply(job.effects, to: image)
        var backdrop: CVPixelBuffer?
        if job.backdrop {
            // The surround is only ever seen blurred, so a small copy is enough.
            let k = 240 / max(image.extent.width, image.extent.height, 1), small = image.transformed(by: CGAffineTransform(scaleX: k, y: k))
            let dim = CIFilter.colorControls(); dim.inputImage = small.clampedToExtent().applyingGaussianBlur(sigma: 9).cropped(to: small.extent); dim.brightness = -0.12; dim.saturation = 1; dim.contrast = 1
            backdrop = dim.outputImage.flatMap { draw($0, small.extent) }
        }
        return (draw(image, image.extent), backdrop)
    }
    private func draw(_ image: CIImage, _ rect: CGRect) -> CVPixelBuffer? {
        let w = max(1, Int(rect.width.rounded())), h = max(1, Int(rect.height.rounded())), key = "\(w)x\(h)"
        if pools[key] == nil {
            if pools.count > 8 { pools = [:] }
            var p: CVPixelBufferPool?
            CVPixelBufferPoolCreate(nil, [kCVPixelBufferPoolMinimumBufferCountKey: 4] as CFDictionary, [kCVPixelBufferPixelFormatTypeKey: kCVPixelFormatType_32BGRA, kCVPixelBufferWidthKey: w, kCVPixelBufferHeightKey: h,
                kCVPixelBufferIOSurfacePropertiesKey: [:] as [String: Any], kCVPixelBufferMetalCompatibilityKey: true] as CFDictionary, &p)
            pools[key] = p
        }
        var out: CVPixelBuffer?
        guard let pool = pools[key], CVPixelBufferPoolCreatePixelBuffer(nil, pool, &out) == kCVReturnSuccess, let out else { return nil }
        CVBufferSetAttachment(out, kCVImageBufferCGColorSpaceKey, Self.sRGB, .shouldPropagate)
        guard let task = try? context.startTask(toRender: image, from: rect, to: CIRenderDestination(pixelBuffer: out).with(Self.sRGB), at: .zero), (try? task.waitUntilCompleted()) != nil else { return nil }
        return out
    }
    static func apply(_ e: MediaEffects, to input: CIImage) -> CIImage {
        guard !e.isNeutral else { return input }
        let box = input.extent
        var i = input
        if e.brightness != 0 || e.contrast != 1 || e.saturation != 1 {
            let f = CIFilter.colorControls(); f.inputImage = i; f.brightness = Float(e.brightness * 0.5); f.contrast = Float(e.contrast); f.saturation = Float(e.saturation); i = f.outputImage ?? i
        }
        if e.hue != 0 { let f = CIFilter.hueAdjust(); f.inputImage = i; f.angle = Float(e.hue * .pi / 180); i = f.outputImage ?? i }
        func mono(_ c: CIColor, _ amount: Double) { let f = CIFilter.colorMonochrome(); f.inputImage = i; f.color = c; f.intensity = Float(amount); i = f.outputImage ?? i }
        if e.monochrome > 0 { mono(CIColor(red: 1, green: 1, blue: 1), e.monochrome) }
        if e.sepia > 0 { let f = CIFilter.sepiaTone(); f.inputImage = i; f.intensity = Float(e.sepia); i = f.outputImage ?? i }
        if e.tintAmount > 0 { mono(CIColor(red: e.tint.r, green: e.tint.g, blue: e.tint.b), e.tintAmount) }
        if e.blur > 0 { i = i.clampedToExtent().applyingGaussianBlur(sigma: e.blur * min(box.width, box.height) * 0.05).cropped(to: box) }
        if e.vignette > 0 {
            let f = CIFilter.vignetteEffect(); f.inputImage = i; f.center = CGPoint(x: box.midX, y: box.midY); f.radius = Float(hypot(box.width, box.height) * 0.42); f.intensity = Float(e.vignette); f.falloff = 0.6; i = f.outputImage ?? i
        }
        return i.cropped(to: box)
    }
}
private extension CIRenderDestination { func with(_ s: CGColorSpace) -> CIRenderDestination { colorSpace = s; return self } }
