import AppKit
import Metal
import QuartzCore

/// Draws a layer tree into a texture at a chosen moment, animations included. Used for delayed outputs, recording and tests.
/// The layers must not belong to a window at the same time.
@MainActor public final class FrameRenderer {
    public let device: MTLDevice
    public let queue: MTLCommandQueue
    public let size: CGSize
    private let renderer: CARenderer
    private var target: MTLTexture

    /// `size` in pixels. Nil when the Mac has no usable graphics device.
    public init?(_ root: CALayer, size: CGSize, scale: Double = 1) {
        guard size.width >= 1, size.height >= 1, let d = MTLCreateSystemDefaultDevice(), let q = d.makeCommandQueue(), let t = Self.texture(d, size) else { return nil }
        device = d; queue = q; self.size = size; target = t
        renderer = CARenderer(mtlTexture: t, options: [kCARendererColorSpace: CGColorSpace(name: CGColorSpace.sRGB)!, kCARendererMetalCommandQueue: q])
        let host = CALayer()
        // Textures count rows from the top, layers from the bottom.
        host.anchorPoint = .zero; host.bounds = CGRect(origin: .zero, size: size)
        root.anchorPoint = .zero; root.position = CGPoint(x: 0, y: size.height); root.bounds = CGRect(x: 0, y: 0, width: size.width / scale, height: size.height / scale)
        root.transform = CATransform3DMakeScale(scale, -scale, 1)
        host.addSublayer(root)
        renderer.layer = host; renderer.bounds = host.bounds
        CATransaction.flush()
    }
    public static func texture(_ d: MTLDevice, _ size: CGSize) -> MTLTexture? {
        let t = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: Int(size.width), height: Int(size.height), mipmapped: false)
        t.usage = [.renderTarget, .shaderRead]; t.storageMode = d.hasUnifiedMemory ? .shared : .managed
        return d.makeTexture(descriptor: t)
    }
    /// Draws the state of the tree at `time` (the clock of `CACurrentMediaTime`) into `texture`, or into the renderer's own.
    @discardableResult public func render(at time: CFTimeInterval = CACurrentMediaTime(), into texture: MTLTexture? = nil) -> MTLTexture {
        let t = texture ?? target
        CATransaction.flush()
        renderer.setDestination(t)
        renderer.beginFrame(atTime: time, timeStamp: nil)
        renderer.addUpdate(renderer.bounds)
        renderer.render()
        renderer.endFrame()
        return t
    }
    /// Draws only what changed since the last call into the renderer's own texture; nil when nothing did, so there is nothing to pass on either.
    /// Meant for every frame of a live signal: unlike `render` it does not hurry the layers of the other windows.
    /// `clears`: the tree has see-through parts, which would otherwise keep showing what was there before.
    public func renderChanges(at time: CFTimeInterval = CACurrentMediaTime(), clears: Bool = false) -> MTLTexture? {
        renderer.beginFrame(atTime: time, timeStamp: nil); defer { renderer.endFrame() }
        guard !renderer.updateBounds().isEmpty else { return nil }
        if clears, let b = queue.makeCommandBuffer() {
            let p = MTLRenderPassDescriptor(); p.colorAttachments[0].texture = target; p.colorAttachments[0].loadAction = .clear; p.colorAttachments[0].storeAction = .store; p.colorAttachments[0].clearColor = MTLClearColor()
            b.makeRenderCommandEncoder(descriptor: p)?.endEncoding(); b.commit()
            renderer.addUpdate(renderer.bounds)
        }
        renderer.render()
        return target
    }
    /// The picture as `renderChanges` left it.
    public var texture: MTLTexture { target }
    /// When the next frame would look different; infinity while everything stands still.
    public var nextChange: CFTimeInterval { renderer.nextFrameTime() }

    /// The picture at `time`. Slow, because it waits for the graphics processor: for tests and stills, not for live use.
    public func image(at time: CFTimeInterval = CACurrentMediaTime()) -> CGImage? {
        let t = render(at: time)
        guard let b = queue.makeCommandBuffer() else { return nil }
        if t.storageMode == .managed, let e = b.makeBlitCommandEncoder() { e.synchronize(resource: t); e.endEncoding() }
        b.commit(); b.waitUntilCompleted()
        let row = t.width * 4
        var bytes = [UInt8](repeating: 0, count: row * t.height)
        t.getBytes(&bytes, bytesPerRow: row, from: MTLRegionMake2D(0, 0, t.width, t.height), mipmapLevel: 0)
        return CGDataProvider(data: Data(bytes) as CFData).flatMap {
            CGImage(width: t.width, height: t.height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: row, space: CGColorSpace(name: CGColorSpace.sRGB)!,
                    bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue), provider: $0, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
        }
    }
}
