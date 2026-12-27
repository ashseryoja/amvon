import AppKit
import AVFoundation
import Core
import ProFormat
import Render
import SwiftUI

/// What a cell needs to know about a slide, read once from the file model and kept until the slide changes.
struct SlideInfo: Equatable {
    struct Badge: Hashable, Identifiable { var id: String; var symbol: String; var title: String; var isEnabled: Bool; var kind: ProAction.Kind? }
    var cue: ProCue, slide: ProSlide?, hash: Int, label: ProLabel?, hotKey: String?, isEnabled: Bool
    var badges: [Badge], advance: ProAdvance?, transition: Core.Transition?, hasNotes: Bool, hasTimer: Bool
    /// Picture or video started by the slide, shown behind its thumbnail.
    var backdrop: ProMedia?
    var media: [URL]
    /// The words are fitted into a style, as they are on the screen.
    var fits = false

    init(_ cue: ProCue, fits: Bool = false) {
        self.cue = cue; self.fits = fits
        let actions = cue.actions
        slide = actions.lazy.compactMap(\.slide).first
        var h = Hasher(); (slide?.raw.encoded() ?? Data()).withUnsafeBytes { h.combine(bytes: $0) }
        label = cue.label.flatMap { $0.text.isEmpty ? nil : $0 }; hotKey = cue.hotKey.flatMap(ProKey.name); isEnabled = cue.isEnabled
        advance = cue.advance; transition = slide.flatMap { ProAction.setsTransition($0.raw.message(5)) ? $0.transition : nil }; hasNotes = !(slide?.notesRTF.map { RichText.parse($0).string.allSatisfy(\.isWhitespace) } ?? true)
        hasTimer = slide?.elements.contains { $0.linkedTimer != nil } ?? false
        badges = actions.filter { $0.kind != .slide && $0.kind != .slideDestination }.map { a in
            let b = Self.face(a); return Badge(id: a.id, symbol: b.0, title: b.1, isEnabled: a.isEnabled, kind: a.kind)
        }
        backdrop = actions.lazy.filter(\.isEnabled).compactMap(\.media).first { $0.content == .image || $0.content == .video }
        media = actions.compactMap { $0.media?.url } + (slide?.elements.compactMap { $0.fillEnabled ? $0.fillMedia?.url : nil } ?? [])
        (backdrop?.raw.encoded() ?? Data()).withUnsafeBytes { h.combine(bytes: $0) }
        hash = h.finalize()
    }
    static func == (a: Self, b: Self) -> Bool { a.cue == b.cue }

    /// Symbol and wording for an action, as badges and menus show it.
    static func face(_ a: ProAction) -> (String, String) {
        let name = a.reference?.name ?? a.name
        func t(_ kind: String) -> String { name.isEmpty ? kind : "\(kind): \(name)" }
        switch a.kind {
        case .media:
            let file = a.media?.url?.deletingPathExtension().lastPathComponent ?? ""
            return switch a.media?.content { case .audio: ("speaker.wave.2", "Audio: \(file)"); case .video: ("film", "Video: \(file)"); case .image: ("photo", "Picture: \(file)"); default: ("photo.on.rectangle", "Media: \(file)") }
        case .macro: return ("square.stack.3d.up", t("Macro")); case .look: return ("rectangle.3.group", t("Look")); case .timer: return ("timer", t("Timer"))
        case .prop: return ("seal", t("Prop")); case .message: return ("text.bubble", t("Message")); case .mask: return ("theatermasks", t("Mask"))
        case .clear: return ("xmark.circle", a.name.isEmpty ? "Clear" : a.name); case .clearGroup: return ("xmark.circle", t("Clear group"))
        case .stage: return ("person.wave.2", "Stage: " + (a.stageAssignments.map(\.layoutName).joined(separator: ", ")))
        case .communication: return ("antenna.radiowaves.left.and.right", t("Device command")); case .audioInput: return ("mic", t("Audio input"))
        default: return ("bolt", name.isEmpty ? "Action \(a.typeCode)" : name)
        }
    }
}

/// One place in the running order. The same slide appears several times when an arrangement repeats its group.
struct SlideEntry: Identifiable, Equatable {
    struct Group: Equatable { var id, name: String; var color: ProColor?; var key: String?; var occurrence: Int; var count: Int }
    var id: String, position: Int, group: Group, indexInGroup: Int, info: SlideInfo
    var cueID: String { info.cue.id }
    var opensGroup: Bool { indexInGroup == 0 }
    var closesGroup: Bool { indexInGroup == group.count - 1 }
}

/// Slower facts about a slide, worked out in the background.
struct SlideFacts: Equatable, Sendable { var text = "", overflows = false, missing: [String] = [] }

/// The theme slide a Look puts over the slides of one screen.
struct ThemeLook: Equatable, Sendable {
    var slide: ProSlide, hash: Int
    /// The look of Bible verses instead of a style.
    var isScripture = false
    init(_ s: ProSlide) { slide = s; var h = Hasher(); s.raw.encoded().withUnsafeBytes { h.combine(bytes: $0) }; hash = h.finalize() }
}

/// Finds media files away from the main thread, by the same rule as `AppContext.resolve`.
struct MediaFinder: Sendable {
    let folder: URL
    func callAsFunction(_ url: URL?) -> URL? {
        guard let url else { return nil }
        if !url.isFileURL || FileManager.default.fileExists(atPath: url.path) { return url }
        let local = folder.appendingPathComponent(url.lastPathComponent)
        return FileManager.default.fileExists(atPath: local.path) ? local : nil
    }
}

enum SlideWork {
    private static func dressed(_ info: SlideInfo, _ slide: ProSlide, _ t: ThemeLook?) -> ProSlide {
        if info.fits, let t, t.isScripture { return Theming.scripture(t.slide, to: slide) }
        return info.fits ? Theming.fit(t?.slide, to: slide) : Theming.apply(t?.slide, to: slide)
    }
    static func facts(_ info: SlideInfo, theme: ThemeLook?, find: MediaFinder) -> SlideFacts {
        guard let slide = info.slide else { return SlideFacts(missing: missing(info, find)) }
        let shown = dressed(info, slide, theme), canvas = shown.size
        // A box that lies outside the picture is hidden on purpose; only visible text can be cut off.
        let cut = shown.elements.contains { e in
            let f = e.frame
            return f.x < canvas.width && f.y < canvas.height && f.x + f.width > 0 && f.y + f.height > 0 && !e.isHidden && RichText.overflows(e)
        }
        // A text that counts along with a timer is stored empty: the name of the timer tells what it is.
        let text = slide.elements.filter { !$0.isHidden }.map { e in let s = RichText.plain(e).trimmingCharacters(in: .whitespacesAndNewlines); return s.isEmpty ? e.linkedTimer ?? s : s }.filter { !$0.isEmpty }.joined(separator: "\n")
        return SlideFacts(text: text, overflows: cut, missing: missing(info, find))
    }
    private static func missing(_ i: SlideInfo, _ find: MediaFinder) -> [String] { i.media.filter { find($0) == nil }.map(\.lastPathComponent) }

    static func picture(_ info: SlideInfo, theme: ThemeLook?, backdrop: Bool, pixels w: Int, find: MediaFinder) -> CGImage? {
        guard let slide = info.slide else { return nil }
        let shown = dressed(info, slide, theme), h = max(1, Int((Double(w) * shown.size.height / max(shown.size.width, 1)).rounded()))
        guard let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        let box = CGRect(x: 0, y: 0, width: w, height: h)
        ctx.setFillColor(.black); ctx.fill(box)
        if backdrop, let m = info.backdrop, let img = Posters.shared.image(find(m.url)) {
            let k = max(box.width / Double(img.width), box.height / Double(img.height)), s = CGSize(width: Double(img.width) * k, height: Double(img.height) * k)
            ctx.interpolationQuality = .medium
            ctx.draw(img, in: CGRect(x: box.midX - s.width / 2, y: box.midY - s.height / 2, width: s.width, height: s.height))
        }
        var r = SlideRenderer(); r.image = { Posters.shared.image(find($0.url)) }
        r.draw(shown, in: ctx, size: box.size)
        return ctx.makeImage()
    }
}

/// Small stills of pictures and videos for thumbnails.
final class Posters: @unchecked Sendable {
    static let shared = Posters()
    private let cache = NSCache<NSURL, CGImage>()
    private init() { cache.totalCostLimit = 64 << 20 }
    func image(_ url: URL?) -> CGImage? {
        guard let url, url.isFileURL else { return nil }
        if let hit = cache.object(forKey: url as NSURL) { return hit }
        var img: CGImage?
        if let src = CGImageSourceCreateWithURL(url as CFURL, nil), CGImageSourceGetCount(src) > 0 {
            img = CGImageSourceCreateThumbnailAtIndex(src, 0, [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceCreateThumbnailWithTransform: true, kCGImageSourceThumbnailMaxPixelSize: 960] as CFDictionary)
        } else {
            let g = AVAssetImageGenerator(asset: AVURLAsset(url: url)); g.appliesPreferredTrackTransform = true; g.maximumSize = CGSize(width: 960, height: 960)
            img = try? g.copyCGImage(at: CMTime(seconds: 1, preferredTimescale: 600), actualTime: nil)
        }
        if let img { cache.setObject(img, forKey: url as NSURL, cost: img.bytesPerRow * img.height) }
        return img
    }
}

/// Finished thumbnails. Drawing runs on a few background threads, newest wishes first dropped when a cell scrolls away.
final class Thumbnails: @unchecked Sendable {
    static let shared = Thumbnails()
    struct Key: Hashable { var slide: Int, theme: Int, backdrop: Bool, pixels: Int }
    private final class Box: NSObject { let k: Key; init(_ k: Key) { self.k = k }; override var hash: Int { k.hashValue }; override func isEqual(_ o: Any?) -> Bool { (o as? Box)?.k == k } }
    private final class Flag: @unchecked Sendable { private let l = NSLock(); private var v = false; var isSet: Bool { l.withLock { v } }; func set() { l.withLock { v = true } } }
    private let cache = NSCache<Box, CGImage>(), queue = OperationQueue()
    private init() { cache.totalCostLimit = 96 << 20; queue.maxConcurrentOperationCount = max(2, min(4, ProcessInfo.processInfo.activeProcessorCount / 2)); queue.qualityOfService = .userInitiated }

    /// Few sizes, so that moving the size slider does not draw everything again at every step.
    static func pixels(_ width: Double) -> Int { [240, 400, 640, 960].first { Double($0) >= width * 1.8 } ?? 1280 }
    static func key(_ i: SlideInfo, _ t: ThemeLook?, _ backdrop: Bool, _ width: Double) -> Key { Key(slide: i.hash, theme: t?.hash ?? 0, backdrop: backdrop, pixels: pixels(width)) }
    func ready(_ k: Key) -> CGImage? { cache.object(forKey: Box(k)) }
    func image(_ k: Key, keeps: Bool = true, draw: @escaping @Sendable () -> CGImage?) async -> CGImage? {
        if let hit = ready(k) { return hit }
        let gone = Flag()
        return await withTaskCancellationHandler {
            await withCheckedContinuation { c in
                queue.addOperation { [self] in
                    if gone.isSet { c.resume(returning: nil); return }
                    let img = ready(k) ?? autoreleasepool { draw() }
                    if keeps, let img { cache.setObject(img, forKey: Box(k), cost: img.bytesPerRow * img.height) }
                    c.resume(returning: img)
                }
            }
        } onCancel: { gone.set() }
    }
}

private struct AppKey: EnvironmentKey { static let defaultValue: AppContext? = nil }
extension EnvironmentValues {
    var app: AppContext? { get { self[AppKey.self] } set { self[AppKey.self] = newValue } }
}
/// A slide as it will look, with its background picture. Timers in its text count along.
struct Thumb: View {
    let info: SlideInfo, theme: ThemeLook?, backdrop: Bool, width: Double, find: MediaFinder
    @Environment(\.app) private var app
    var body: some View {
        if info.hasTimer, let app { CountingThumb(app, self).id(info.hash) } else { StillThumb(info: info, theme: theme, backdrop: backdrop, width: width, find: find) }
    }
}
/// Only these cells follow the clock; the pictures of single seconds are not kept.
private struct CountingThumb: View {
    let app: AppContext, thumb: Thumb
    @StateObject private var times: Part<[String]>
    init(_ a: AppContext, _ t: Thumb) { app = a; thumb = t; let s = t.info.slide!; _times = StateObject(wrappedValue: Part(a.live) { _ in LiveValues(a).signature(s) }) }
    var body: some View {
        StillThumb(info: now, theme: thumb.theme, backdrop: thumb.backdrop, width: thumb.width, find: thumb.find, keeps: false)
    }
    private var now: SlideInfo {
        var i = thumb.info; i.slide = i.slide.map(LiveValues(app).withTimers)
        var h = Hasher(); h.combine(i.hash); h.combine(times.value); i.hash = h.finalize(); return i
    }
}
private struct StillThumb: View {
    let info: SlideInfo, theme: ThemeLook?, backdrop: Bool, width: Double, find: MediaFinder
    var keeps = true
    @State private var image: CGImage?
    var body: some View {
        let key = Thumbnails.key(info, theme, backdrop, width), size = theme?.slide.size ?? info.slide?.size ?? ProSize(16, 9)
        ZStack {
            Color.black
            if info.slide == nil { Image(systemName: info.badges.first?.symbol ?? "rectangle.dashed").font(DS.text(20, .light)).foregroundStyle(DS.ink3) }
            else if let img = Thumbnails.shared.ready(key) ?? image { Image(decorative: img, scale: 2).resizable().interpolation(.medium) }
        }.aspectRatio(size.width / max(size.height, 1), contentMode: .fit)
            .task(id: key) {
                guard Thumbnails.shared.ready(key) == nil else { return }
                let (i, t, b, f) = (info, theme, backdrop, find)
                if let img = await Thumbnails.shared.image(key, keeps: keeps, draw: { SlideWork.picture(i, theme: t, backdrop: b, pixels: key.pixels, find: f) }), !Task.isCancelled { image = img }
            }
    }
}
