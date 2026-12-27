import Metal
import Core

/// One finished picture in memory the graphics processor and the NDI library share, so nothing is copied.
/// Whoever still needs it holds on to it; the pool hands it out again after that.
final class SignalFrame: @unchecked Sendable {
    let buffer: MTLBuffer, width: Int, height: Int, hasAlpha: Bool
    init(buffer: MTLBuffer, width: Int, height: Int, hasAlpha: Bool) { self.buffer = buffer; self.width = width; self.height = height; self.hasAlpha = hasAlpha }
    var stride: Int { width * 2 }
    static func bytes(_ w: Int, _ h: Int, alpha: Bool) -> Int { w * h * (alpha ? 3 : 2) }
}

/// Turns the picture of a screen into the form NDI takes without converting it itself: brightness for every pixel, colour for every second one, and the see-through part behind it.
/// Always by BT.709: the documentation names other standards for small and very large pictures, but the library reads every size this way.
@MainActor final class SignalConverter {
    private struct Settings { var width: UInt32, height: UInt32, alpha: UInt32, straightens: UInt32 }
    private let device: MTLDevice, pipeline: MTLComputePipelineState
    private var pool: [SignalFrame] = [], shape = (0, 0, false)
    private(set) var made = 0
    private static var pipelines: [ObjectIdentifier: MTLComputePipelineState] = [:]

    init?(_ d: MTLDevice) {
        device = d
        if let p = Self.pipelines[ObjectIdentifier(d)] { pipeline = p; return }
        guard let l = try? d.makeLibrary(source: Self.source, options: nil), let f = l.makeFunction(name: "convert"), let p = try? d.makeComputePipelineState(function: f) else { return nil }
        pipeline = p; Self.pipelines[ObjectIdentifier(d)] = p
    }
    /// A frame nobody uses any more, or a new one.
    private func free(_ w: Int, _ h: Int, _ alpha: Bool) -> SignalFrame? {
        if shape != (w, h, alpha) { pool = []; shape = (w, h, alpha) }
        for i in pool.indices where isKnownUniquelyReferenced(&pool[i]) { return pool[i] }
        // Enough for the longest delay; more would mean the receiver's side is stuck.
        guard pool.count < 70, let b = device.makeBuffer(length: SignalFrame.bytes(w, h, alpha: alpha), options: .storageModeShared) else { return nil }
        let f = SignalFrame(buffer: b, width: w, height: h, hasAlpha: alpha)
        pool.append(f); made += 1
        return f
    }
    /// `done` runs on a thread of the graphics driver when the frame is ready.
    func convert(_ t: MTLTexture, on queue: MTLCommandQueue, alpha: NDISignal.Alpha, done: @escaping @Sendable (SignalFrame) -> Void) {
        let w = t.width & ~1, h = t.height
        guard let f = free(w, h, alpha != .none), let c = queue.makeCommandBuffer(), let e = c.makeComputeCommandEncoder() else { return }
        var s = Settings(width: UInt32(w), height: UInt32(h), alpha: f.hasAlpha ? 1 : 0, straightens: alpha == .straight ? 1 : 0)
        e.setComputePipelineState(pipeline); e.setTexture(t, index: 0); e.setBuffer(f.buffer, offset: 0, index: 0); e.setBytes(&s, length: MemoryLayout<Settings>.stride, index: 1)
        let wide = pipeline.threadExecutionWidth
        e.dispatchThreads(MTLSize(width: w / 2, height: h, depth: 1), threadsPerThreadgroup: MTLSize(width: wide, height: max(1, pipeline.maxTotalThreadsPerThreadgroup / wide), depth: 1))
        e.endEncoding()
        c.addCompletedHandler { c in if c.error == nil { done(f) } }
        c.commit()
    }
    /// Two pixels share the mean of their colours, which comes out sharpest at the receivers. Straight colours get back the strength they had before they were darkened by their see-through part.
    private static let source = """
    #include <metal_stdlib>
    using namespace metal;
    struct Settings { uint width, height, alpha, straightens; };
    static float4 pick(texture2d<float, access::read> t, uint x, uint y, constant Settings &s) {
        float4 p = t.read(uint2(x, y));
        if (s.straightens && p.a > 0.0) p.rgb = min(p.rgb / p.a, 1.0);
        return p;
    }
    kernel void convert(texture2d<float, access::read> t [[texture(0)]], device uchar *out [[buffer(0)]], constant Settings &s [[buffer(1)]], uint2 g [[thread_position_in_grid]]) {
        uint x = g.x * 2, y = g.y;
        float4 a = pick(t, x, y, s), b = pick(t, x + 1, y, s);
        const float3 k = float3(0.2126, 0.7152, 0.0722);
        float3 c = (a.rgb + b.rgb) / 2.0;
        float cy = dot(c, k), ya = dot(a.rgb, k), yb = dot(b.rgb, k);
        float u = (c.b - cy) / (2.0 * (1.0 - k.z)), v = (c.r - cy) / (2.0 * (1.0 - k.x));
        uint at = g.y * s.width * 2 + g.x * 4;
        out[at] = uchar(round(128.0 + 224.0 * u)); out[at + 1] = uchar(round(16.0 + 219.0 * ya)); out[at + 2] = uchar(round(128.0 + 224.0 * v)); out[at + 3] = uchar(round(16.0 + 219.0 * yb));
        if (s.alpha) { uint o = s.width * s.height * 2 + g.y * s.width + g.x * 2; out[o] = uchar(round(a.a * 255.0)); out[o + 1] = uchar(round(b.a * 255.0)); }
    }
    """
}
