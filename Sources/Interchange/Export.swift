import AVFoundation
import AppKit
import Core
import ProFormat
import Render

public struct ExportOptions: Codable, Equatable, Sendable {
    public enum Format: String, Codable, CaseIterable, Sendable {
        case pro, bundle, text, pdf, png
        public var title: String { switch self { case .pro: "Presentation"; case .bundle: "Bundle"; case .text: "Text"; case .pdf: "PDF"; case .png: "Pictures" } }
        public var help: String {
            switch self {
            case .pro: "The .pro file as it is. Pictures and videos stay where they are."
            case .bundle: "One file with the presentations and all pictures, videos and sounds they use, for another Mac with Amvon."
            case .text: "The words, with the names of the groups."
            case .pdf: "Every slide as a page, or several on one sheet."
            case .png: "Every slide as a PNG picture, in a folder."
            }
        }
        public var symbol: String { switch self { case .pro: "doc"; case .bundle: "shippingbox"; case .text: "text.alignleft"; case .pdf: "doc.richtext"; case .png: "photo.on.rectangle" } }
    }
    public var format = Format.pro
    public var width = 1920, perPage = 1, groupNames = true, includesMedia = true, transparent = false, skipsDisabled = true
    /// Show the slides as this screen does in the live Look, instead of in their own style.
    public var usesLook = true
    public init() {}
}

/// A slide as it is exported: its look, and the background that would be on air with it.
public struct ExportSlide: Sendable { public var group: String, name: String, slide: ProSlide, media: URL?, isVideo: Bool }

public enum Exporter {
    /// Slides in running order. A background stays until another one replaces it or a clear action removes it, as in a live show.
    /// `verses`: the look of Bible verses, if they have one of their own.
    public static func slides(_ p: ProPresentation, theme: ProSlide?, verses: ProSlide? = nil, skipsDisabled: Bool = true) -> [ExportSlide] {
        var out: [ExportSlide] = [], media: URL?, isVideo = false
        for (g, c) in p.sequence() where c.isEnabled || !skipsDisabled {
            for a in c.actions where a.isEnabled {
                if a.kind == .clear, a.raw.message(26)?.int(4) != 1, [0, 2].contains(a.raw.message(26)?.int(2) ?? 0) { media = nil }
                if let m = a.media, m.content == .image || m.content == .video { media = m.url; isVideo = m.content == .video }
            }
            if let s = c.slide { out.append(ExportSlide(group: g.name, name: c.name, slide: p.isScripture(c) ? verses.map { Theming.scripture($0, to: s) } ?? Theming.fit(theme, to: s) : Theming.apply(theme, to: s), media: media, isVideo: isVideo)) }
        }
        return out
    }
    public static func text(_ p: ProPresentation, groupNames: Bool = true, skipsDisabled: Bool = true) -> String {
        var out = "", last: String?
        for (g, c) in p.sequence() where c.isEnabled || !skipsDisabled {
            let t = (c.slide?.elements ?? []).filter { $0.rtf != nil && !$0.isHidden }.map(Plain.text).filter { !$0.isEmpty }.joined(separator: "\n")
            if groupNames, g.id != last, !g.name.isEmpty { out += "[\(g.name)]\n" }
            last = g.id
            if !t.isEmpty { out += t + "\n\n" }
        }
        return out.trimmingCharacters(in: .newlines) + "\n"
    }

    /// Finds the file behind a reference the way the live output does.
    static func resolve(_ u: URL?, mediaFolder: URL) -> URL? {
        guard let u else { return nil }
        if FileManager.default.fileExists(atPath: u.path) { return u }
        let local = mediaFolder.appendingPathComponent(u.lastPathComponent)
        return FileManager.default.fileExists(atPath: local.path) ? local : nil
    }
    static func image(_ s: ExportSlide, width: Int, options o: ExportOptions, mediaFolder: URL) async -> CGImage? {
        let w = Double(width), size = CGSize(width: w, height: (w * s.slide.size.height / max(s.slide.size.width, 1)).rounded())
        guard let ctx = CGContext(data: nil, width: Int(size.width), height: Int(size.height), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        let clear = o.transparent && o.format == .png
        if !clear { ctx.setFillColor(.black); ctx.fill(CGRect(origin: .zero, size: size)) }
        if o.includesMedia, !clear, let u = resolve(s.media, mediaFolder: mediaFolder), let img = s.isVideo ? await frame(u) : ImageCache.shared.image(u) {
            let k = max(size.width / Double(img.width), size.height / Double(img.height)), iw = Double(img.width) * k, ih = Double(img.height) * k
            ctx.draw(img, in: CGRect(x: (size.width - iw) / 2, y: (size.height - ih) / 2, width: iw, height: ih))
        }
        var r = SlideRenderer(); r.image = { ImageCache.shared.image(resolve($0.url, mediaFolder: mediaFolder)) }; r.drawsBackground = !clear
        guard let drawn = r.image(s.slide, pixels: size) else { return nil }
        ctx.draw(drawn, in: CGRect(origin: .zero, size: size))
        return ctx.makeImage()
    }
    private static func frame(_ u: URL) async -> CGImage? {
        let g = AVAssetImageGenerator(asset: AVURLAsset(url: u)); g.appliesPreferredTrackTransform = true; g.maximumSize = CGSize(width: 3840, height: 2160)
        g.requestedTimeToleranceBefore = .positiveInfinity; g.requestedTimeToleranceAfter = .positiveInfinity
        return try? await g.image(at: CMTime(seconds: 1, preferredTimescale: 600)).image
    }
    /// Writes numbered pictures into a new folder and returns it.
    public static func pictures(_ slides: [ExportSlide], name: String, to parent: URL, options o: ExportOptions, mediaFolder: URL, progress: @escaping @Sendable (Progress) -> Void = { _ in }) async throws -> URL {
        guard !slides.isEmpty else { throw ImportError.empty(name) }
        let fm = FileManager.default, part = parent.appendingPathComponent(".amvon-\(UUID().uuidString)"), final = FileName.free(parent, FileName.safe(name), "")
        try fm.createDirectory(at: part, withIntermediateDirectories: true)
        do {
            for (i, s) in slides.enumerated() {
                try Task.checkCancellation(); progress(Progress("Drawing slides", i, slides.count))
                guard let img = await image(s, width: o.width, options: o, mediaFolder: mediaFolder), let png = NSBitmapImageRep(cgImage: img).representation(using: .png, properties: [:]) else { throw CocoaError(.fileWriteUnknown) }
                try png.write(to: part.appendingPathComponent(FileName.safe(String(format: "%03d", i + 1) + (s.group.isEmpty ? "" : " \(s.group)")) + ".png"))
            }
            try fm.moveItem(at: part, to: final)
        } catch { try? fm.removeItem(at: part); throw error }
        return final
    }
    /// One slide per page, or a sheet of several with group names, for musicians and the sound desk.
    public static func pdf(_ slides: [ExportSlide], title: String, to url: URL, options o: ExportOptions, mediaFolder: URL, progress: @escaping @Sendable (Progress) -> Void = { _ in }) async throws {
        guard let first = slides.first else { throw ImportError.empty(title) }
        let part = url.deletingLastPathComponent().appendingPathComponent(".amvon-\(UUID().uuidString).part")
        let ratio = first.slide.size.height / max(first.slide.size.width, 1), grid = o.perPage > 1
        var page = grid ? CGRect(x: 0, y: 0, width: 595, height: 842) : CGRect(x: 0, y: 0, width: 960, height: 960 * ratio)
        guard let ctx = CGContext(part as CFURL, mediaBox: &page, [kCGPDFContextTitle: title, kCGPDFContextCreator: "Amvon"] as CFDictionary) else { throw CocoaError(.fileWriteUnknown) }
        do {
            let columns = o.perPage <= 1 ? 1 : o.perPage <= 3 ? 1 : o.perPage <= 8 ? 2 : 3, rows = max(1, (o.perPage + columns - 1) / columns), count = columns * rows
            let margin = 36.0, gap = 14.0, caption = o.groupNames ? 14.0 : 0, header = 26.0
            let cw = (page.width - margin * 2 - gap * Double(columns - 1)) / Double(columns), ch = (page.height - margin * 2 - header - gap * Double(rows - 1)) / Double(rows)
            for (i, s) in slides.enumerated() {
                try Task.checkCancellation(); progress(Progress("Drawing slides", i, slides.count))
                guard let img = await image(s, width: grid ? 1000 : o.width, options: o, mediaFolder: mediaFolder) else { throw CocoaError(.fileWriteUnknown) }
                let packed = s.media == nil ? img : jpeg(img) // photographs would make the file enormous otherwise
                let n = i % count
                if n == 0 {
                    ctx.beginPDFPage(nil)
                    if grid { draw(title, in: CGRect(x: margin, y: page.height - margin - 14, width: page.width - margin * 2 - 60, height: 16), size: 11, ctx); draw("\(i / count + 1) / \((slides.count + count - 1) / count)", in: CGRect(x: page.width - margin - 60, y: page.height - margin - 14, width: 60, height: 16), size: 9, ctx, right: true) }
                }
                if grid {
                    let h = min(ch - caption, cw * ratio), w = h / ratio
                    let x = margin + Double(n % columns) * (cw + gap), top = page.height - margin - header - Double(n / columns) * (ch + gap)
                    let r = CGRect(x: x, y: top - h, width: w, height: h)
                    ctx.draw(packed, in: r)
                    if o.groupNames { draw("\(i + 1)  \(s.group)", in: CGRect(x: x, y: r.minY - caption, width: w, height: caption - 2), size: 8, ctx) }
                } else { let k = page.width / s.slide.size.width, h = s.slide.size.height * k; ctx.draw(packed, in: CGRect(x: 0, y: (page.height - h) / 2, width: page.width, height: h)) }
                if n == count - 1 || i == slides.count - 1 { ctx.endPDFPage() }
            }
            ctx.closePDF()
            if FileManager.default.fileExists(atPath: url.path) { _ = try FileManager.default.replaceItemAt(url, withItemAt: part) } else { try FileManager.default.moveItem(at: part, to: url) }
        } catch { ctx.closePDF(); try? FileManager.default.removeItem(at: part); throw error }
    }
    private static func jpeg(_ i: CGImage) -> CGImage {
        guard let d = NSBitmapImageRep(cgImage: i).representation(using: .jpeg, properties: [.compressionFactor: 0.88]), let p = CGDataProvider(data: d as CFData), let j = CGImage(jpegDataProviderSource: p, decode: nil, shouldInterpolate: true, intent: .defaultIntent) else { return i }
        return j
    }
    private static func draw(_ s: String, in r: CGRect, size: Double, _ ctx: CGContext, right: Bool = false) {
        let p = NSMutableParagraphStyle(); p.lineBreakMode = .byTruncatingTail; p.alignment = right ? .right : .left
        NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: false)
        NSAttributedString(string: s, attributes: [.font: NSFont.systemFont(ofSize: size), .foregroundColor: NSColor.black, .paragraphStyle: p]).draw(with: r, options: [.usesLineFragmentOrigin])
        NSGraphicsContext.restoreGraphicsState()
    }
}
