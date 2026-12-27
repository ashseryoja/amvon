import AppKit
import Core
import ProFormat

/// Where the text is over time: a first pass, then an endless loop. Offsets run along the reading direction, starting at the edge of the box.
struct TickerMotion: Equatable {
    var start: Double, firstEnd: Double, firstDuration: Double, period: Double, loopDuration: Double, copies: Int
    /// `box` and `text` are lengths along the direction of movement; `speed` is in the same units per second.
    init(_ s: ProScroller, box: Double, text: Double, speed: Double) {
        let v = max(speed, 1)
        start = s.startsOffScreen ? box : 0
        if s.repeats {
            period = max(text + max(0, s.gap) * box, 1); firstEnd = 0; firstDuration = start / v; loopDuration = period / v
            copies = Int((box / period).rounded(.up)) + 1
        } else {
            firstEnd = s.startsOffScreen ? -text : min(0, box - text)
            firstDuration = (start - firstEnd) / v; period = 0; loopDuration = 0; copies = 1
        }
    }
    func offset(at t: Double) -> Double {
        if t < firstDuration { return start + (firstEnd - start) * t / firstDuration }
        return loopDuration > 0 ? -period * ((t - firstDuration) / loopDuration).truncatingRemainder(dividingBy: 1) : firstEnd
    }
}

extension ProScroller { var isHorizontal: Bool { direction == .left || direction == .right } }

/// The moving text of one element. The window server moves it, so it stays smooth whatever the app is doing.
@MainActor final class TickerLayer {
    let layer = CALayer()
    private let track = CALayer()

    init() { for l in [layer, track] { l.actions = noActions; l.anchorPoint = .zero }; layer.masksToBounds = true; layer.addSublayer(track) }

    /// The full text on a strip of its own, cut into tiles that fit a texture.
    static func jobs(_ e: ProElement, live: LiveContent, scale: Double, files: [URL: URL]) -> (jobs: [PartJob], strip: CGSize) {
        let s = e.scroller
        var strip = e, f = e.frame
        strip.raw.set(9, nil); strip.rotation = 0; strip.opacity = 1; strip.fillEnabled = false; strip.strokeEnabled = false; strip.textScaling = .none; strip.margins = ProInsets()
        if s.isHorizontal { strip.lineTransform = .singleLine }
        let text = TextLayout(strip, override: live.text)
        if s.isHorizontal { f = ProRect(0, 0, (text.text.size().width + 8).rounded(.up), f.height) }
        else { f = ProRect(0, 0, f.width, text.height.rounded(.up) + 4); strip.verticalAlignment = .top }
        strip.frame = f
        var slide = ProSlide(size: ProSize(max(f.width, 1), max(f.height, 1)))
        slide.elements = [strip]
        let size = CGSize(width: max(f.width, 1), height: max(f.height, 1)), step = max(64, (4096 / max(scale, 0.01)).rounded(.down))
        var jobs: [PartJob] = []
        for x in stride(from: 0, to: size.width, by: step) { for y in stride(from: 0, to: size.height, by: step) {
            let r = CGRect(x: x, y: y, width: min(step, size.width - x), height: min(step, size.height - y))
            jobs.append(PartJob(part: SlidePlan.Part(kind: .ticker, elements: [strip], region: r, element: e.id), slide: slide, canvas: size, scale: scale, live: LiveContent(text: live.text), files: files))
        } }
        return (jobs, size)
    }
    /// `restart` false keeps the text moving where it is, for a change of size or of a word.
    func show(_ pictures: [PartJob.Picture?], strip: CGSize, of e: ProElement, canvas: CGSize, restart: Bool) {
        let s = e.scroller
        let box = CGSize(width: max(1, e.frame.width), height: max(1, e.frame.height)), flat = s.isHorizontal
        layer.bounds = CGRect(origin: .zero, size: box); track.bounds = layer.bounds
        let unit = flat ? canvas.width / 1920 * 400 : canvas.height / 1080 * 200
        let m = TickerMotion(s, box: flat ? box.width : box.height, text: flat ? strip.width : strip.height, speed: min(max(s.rate, 0.01), 4) * unit)
        var tiles: [CALayer] = []
        for i in 0..<m.copies {
            let shift = Double(i) * m.period
            for p in pictures.compactMap({ $0 }) {
                let t = CALayer(); t.actions = noActions; t.anchorPoint = .zero; t.contents = p.image; t.contentsGravity = .resize
                var o = CGPoint(x: p.frame.minX, y: box.height - p.frame.maxY)
                switch s.direction {
                case .left: o.x += shift
                case .right: o.x += box.width - strip.width - shift
                case .up: o.y -= shift
                case .down: o.y += strip.height - box.height + shift
                }
                t.frame = CGRect(origin: o, size: p.frame.size)
                tiles.append(t)
            }
        }
        track.sublayers = tiles
        let sign = s.direction == .left || s.direction == .down ? 1.0 : -1.0, key = flat ? "transform.translation.x" : "transform.translation.y"
        track.setValue((m.loopDuration > 0 ? 0 : m.firstEnd) * sign, forKeyPath: key)
        if restart || track.animationKeys()?.isEmpty != false {
            track.removeAllAnimations()
            func move(_ name: String, _ from: Double, _ to: Double, _ length: Double, after: Double, forever: Bool) {
                guard length > 0 else { return }
                let a = CABasicAnimation(keyPath: key); a.fromValue = from * sign; a.toValue = to * sign; a.duration = length
                a.beginTime = track.convertTime(CACurrentMediaTime(), from: nil) + after; a.timingFunction = CAMediaTimingFunction(name: .linear)
                if forever { a.repeatCount = .infinity } else { a.fillMode = .backwards }
                track.add(a, forKey: name)
            }
            move("loop", 0, -m.period, m.loopDuration, after: m.firstDuration, forever: true)
            move("first", m.start, m.firstEnd, m.firstDuration, after: 0, forever: false)
        }
        if s.fadeStart + s.fadeEnd > 0 {
            let g = CAGradientLayer(); g.actions = noActions; g.frame = layer.bounds
            g.startPoint = flat ? CGPoint(x: 0, y: 0.5) : CGPoint(x: 0.5, y: 1); g.endPoint = flat ? CGPoint(x: 1, y: 0.5) : CGPoint(x: 0.5, y: 0)
            let solid = CGColor(gray: 0, alpha: 1), clear = CGColor(gray: 0, alpha: 0)
            g.colors = [s.fadeStart > 0 ? clear : solid, solid, solid, s.fadeEnd > 0 ? clear : solid]
            g.locations = [0, NSNumber(value: min(s.fadeStart, 0.5)), NSNumber(value: max(1 - s.fadeEnd, 0.5)), 1]
            layer.mask = g
        } else { layer.mask = nil }
    }
}
