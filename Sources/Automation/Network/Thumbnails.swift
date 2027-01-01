import AppKit
import AVFoundation
import Core
import ProFormat
import Render

/// Small slide pictures over their background media, drawn off the main thread.
actor Thumbnails {
    private let cache: NSCache<NSString, NSData> = { let c = NSCache<NSString, NSData>(); c.totalCostLimit = 48 << 20; return c }()
    nonisolated static func version(_ cue: ProCue, _ slide: ProSlide) -> String {
        var h = Hasher64(); h.add(slide.raw.encoded())
        for a in cue.actions where a.isEnabled { if let u = a.media?.url { h.add(Data(u.absoluteString.utf8)) } }
        return String(h.value, radix: 36)
    }
    func jpeg(_ slide: ProSlide, background: MediaItem?, width: Int, find: MediaFinder, key: String) async -> Data? {
        if let hit = cache.object(forKey: key as NSString) { return hit as Data }
        let size = CGSize(width: Double(width), height: (Double(width) * slide.size.height / max(1, slide.size.width)).rounded())
        guard let ctx = CGContext(data: nil, width: Int(size.width), height: max(1, Int(size.height)), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else { return nil }
        ctx.setFillColor(.black); ctx.fill(CGRect(origin: .zero, size: size))
        if let b = background, let image = ImageCache.shared.image(URL(fileURLWithPath: b.path), from: b.inPoint) {
            let k = max(size.width / Double(image.width), size.height / Double(image.height)), w = Double(image.width) * k, h = Double(image.height) * k
            ctx.draw(image, in: CGRect(x: (size.width - w) / 2, y: (size.height - h) / 2, width: w, height: h))
        }
        var r = SlideRenderer(); r.image = { ImageCache.shared.image(find($0.url), from: $0.start) }
        if let i = r.image(slide, pixels: size) { ctx.draw(i, in: CGRect(origin: .zero, size: size)) }
        guard let done = ctx.makeImage(), let data = NSBitmapImageRep(cgImage: done).representation(using: .jpeg, properties: [.compressionFactor: 0.8]) else { return nil }
        cache.setObject(data as NSData, forKey: key as NSString, cost: data.count)
        return data
    }
}
/// FNV-1a: the same number after a restart, unlike Swift's own hashes.
struct Hasher64 { private(set) var value: UInt64 = 0xcbf29ce484222325; mutating func add(_ d: Data) { for b in d { value = (value ^ UInt64(b)) &* 0x100000001b3 } } }
