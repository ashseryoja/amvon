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
    func jpeg(_ slide: ProSlide, background: MediaItem?, width: Int, key: String) async -> Data? {
        if let hit = cache.object(forKey: key as NSString) { return hit as Data }
        let size = CGSize(width: Double(width), height: (Double(width) * slide.size.height / max(1, slide.size.width)).rounded())
        guard let ctx = CGContext(data: nil, width: Int(size.width), height: max(1, Int(size.height)), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else { return nil }
        ctx.setFillColor(.black); ctx.fill(CGRect(origin: .zero, size: size))
        if let b = background, let image = await picture(b, size) {
            let k = max(size.width / Double(image.width), size.height / Double(image.height)), w = Double(image.width) * k, h = Double(image.height) * k
            ctx.draw(image, in: CGRect(x: (size.width - w) / 2, y: (size.height - h) / 2, width: w, height: h))
        }
        if let i = SlideRenderer().image(slide, pixels: size) { ctx.draw(i, in: CGRect(origin: .zero, size: size)) }
        guard let done = ctx.makeImage(), let data = NSBitmapImageRep(cgImage: done).representation(using: .jpeg, properties: [.compressionFactor: 0.8]) else { return nil }
        cache.setObject(data as NSData, forKey: key as NSString, cost: data.count)
        return data
    }
    private func picture(_ m: MediaItem, _ size: CGSize) async -> CGImage? {
        let url = URL(fileURLWithPath: m.path)
        if m.kind == .image { return ImageCache.shared.image(url) }
        let g = AVAssetImageGenerator(asset: AVURLAsset(url: url)); g.appliesPreferredTrackTransform = true; g.maximumSize = CGSize(width: size.width * 2, height: size.height * 2)
        return try? await g.image(at: CMTime(seconds: max(m.inPoint, 0.5), preferredTimescale: 600)).image
    }
}
/// FNV-1a: the same number after a restart, unlike Swift's own hashes.
struct Hasher64 { private(set) var value: UInt64 = 0xcbf29ce484222325; mutating func add(_ d: Data) { for b in d { value = (value ^ UInt64(b)) &* 0x100000001b3 } } }
