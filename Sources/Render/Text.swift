import AppKit
import Core
import ProFormat

public extension ProColor {
    var cg: CGColor { CGColor(srgbRed: r, green: g, blue: b, alpha: a) }
    var ns: NSColor { NSColor(srgbRed: r, green: g, blue: b, alpha: a) }
    init(_ c: NSColor) { let c = c.usingColorSpace(.sRGB) ?? .white; self.init(c.redComponent, c.greenComponent, c.blueComponent, c.alphaComponent) }
}
public extension NSAttributedString {
    var fullRange: NSRange { NSRange(location: 0, length: length) }
    var rtfData: Data? { rtf(from: fullRange, documentAttributes: [:]) }
}

public enum RichText {
    private static let cache: NSCache<NSData, NSAttributedString> = { let c = NSCache<NSData, NSAttributedString>(); c.countLimit = 4000; return c }()
    public static func parse(_ rtf: Data?) -> NSAttributedString {
        guard let rtf, !rtf.isEmpty else { return NSAttributedString() }
        if let hit = cache.object(forKey: rtf as NSData) { return hit }
        let s = NSAttributedString(rtf: rtf, documentAttributes: nil) ?? NSAttributedString()
        cache.setObject(s, forKey: rtf as NSData)
        return s
    }
    public static func plain(_ e: ProElement) -> String { parse(e.rtf).string }

    public static func attributes(font: String, size: Double, color: ProColor, alignment: ProElement.Alignment = .center) -> [NSAttributedString.Key: Any] {
        let p = NSMutableParagraphStyle(); p.alignment = alignment.ns
        return [.font: NSFont(name: font, size: size) ?? .systemFont(ofSize: size), .foregroundColor: color.ns, .paragraphStyle: p]
    }
    /// Text as it appears on screen: line transform, then capitals. Stored text is never changed by either.
    public static func display(_ e: ProElement, override: NSAttributedString? = nil) -> NSAttributedString {
        var s = override ?? parse(e.rtf)
        switch e.lineTransform {
        case .none: break
        case .singleLine: s = replacing(s, "[\\r\\n\\u{2028}\\u{2029}]+", " ")
        case .replaceReturns: s = replacing(s, "[\\r\\n\\u{2028}\\u{2029}]+", NSRegularExpression.escapedTemplate(for: e.raw.at(1, 13)?.string(11) ?? " "))
        case .wordPerLine: s = replacing(s, "\\s+", "\n")
        case .characterPerLine: s = replacing(replacing(s, "\\s+", ""), "(?<=.)(?=.)", "\n")
        }
        switch e.capitalization {
        case .none: return s
        case .allCaps, .smallCaps: return mapRuns(s) { $0.uppercased() }
        case .title, .start: return replacingWords(s)
        }
    }
    static func mapRuns(_ s: NSAttributedString, _ f: (String) -> String) -> NSAttributedString {
        let out = NSMutableAttributedString()
        s.enumerateAttributes(in: s.fullRange) { a, r, _ in out.append(NSAttributedString(string: f((s.string as NSString).substring(with: r)), attributes: a)) }
        return out
    }
    private static func replacing(_ s: NSAttributedString, _ pattern: String, _ template: String) -> NSAttributedString {
        let m = NSMutableAttributedString(attributedString: s)
        guard let re = try? NSRegularExpression(pattern: pattern) else { return s }
        re.replaceMatches(in: m.mutableString, range: m.fullRange, withTemplate: template)
        return m
    }
    private static func replacingWords(_ s: NSAttributedString) -> NSAttributedString {
        let m = NSMutableAttributedString(attributedString: s)
        var ranges: [NSRange] = []
        (s.string as NSString).enumerateSubstrings(in: s.fullRange, options: .byWords) { _, r, _, _ in ranges.append(r) }
        for r in ranges.reversed() where r.length > 0 {
            let first = (m.string as NSString).rangeOfComposedCharacterSequence(at: r.location)
            m.replaceCharacters(in: first, with: (m.string as NSString).substring(with: first).uppercased())
        }
        return m
    }
    public static func scaled(_ s: NSAttributedString, by k: Double) -> NSAttributedString {
        guard k != 1 else { return s }
        let m = NSMutableAttributedString(attributedString: s)
        s.enumerateAttributes(in: s.fullRange) { a, r, _ in
            if let f = a[.font] as? NSFont, let g = NSFont(descriptor: f.fontDescriptor, size: f.pointSize * k) { m.addAttribute(.font, value: g, range: r) }
            if let p = (a[.paragraphStyle] as? NSParagraphStyle)?.mutableCopy() as? NSMutableParagraphStyle {
                p.minimumLineHeight *= k; p.maximumLineHeight *= k; p.lineSpacing *= k; p.paragraphSpacing *= k; p.paragraphSpacingBefore *= k
                m.addAttribute(.paragraphStyle, value: p, range: r)
            }
            if let v = a[.kern] as? Double { m.addAttribute(.kern, value: v * k, range: r) }
        }
        return m
    }
    public static func height(_ s: NSAttributedString, width: Double) -> Double {
        s.length == 0 ? 0 : s.boundingRect(with: CGSize(width: width, height: .greatestFiniteMagnitude), options: [.usesLineFragmentOrigin, .usesFontLeading]).height
    }
    /// Applies the box's scaling mode. The result may be taller than `size` when scaling is off; callers clip.
    public static func fitted(_ s: NSAttributedString, size: ProSize, mode: ProElement.Scaling) -> NSAttributedString {
        guard s.length > 0, size.width > 1, size.height > 1, mode != .none, mode != .container else { return s }
        func fits(_ k: Double) -> Bool {
            let t = scaled(s, by: k)
            guard height(t, width: size.width) <= size.height else { return false }
            let longest = t.string.components(separatedBy: .whitespacesAndNewlines).max { $0.count < $1.count } ?? ""
            let r = (t.string as NSString).range(of: longest)
            return r.length == 0 || t.attributedSubstring(from: r).size().width <= size.width
        }
        var lo = 0.05, hi = 1.0
        if fits(1) {
            guard mode != .fontDown else { return s }
            lo = 1; hi = 2
            while hi < 40, fits(hi) { lo = hi; hi *= 2 }
        } else if mode == .fontUp { return s }
        for _ in 0..<10 { let k = (lo + hi) / 2; if fits(k) { lo = k } else { hi = k } }
        return scaled(s, by: lo)
    }
    /// True when the text does not fit its box and will be cut off.
    public static func overflows(_ e: ProElement) -> Bool {
        guard e.rtf != nil, e.textScaling == .none || e.textScaling == .fontUp else { return false }
        return height(display(e), width: e.frame.width) > e.frame.height + 1
    }
}
public extension ProElement.Alignment {
    var ns: NSTextAlignment { switch self { case .left: .left; case .right: .right; case .center: .center; case .justified: .justified; case .natural: .natural } }
}

/// The "common style": shows any slide in the look of a theme slide without touching the song file. Rules: SPEC.md 10b.
public enum Theming {
    public static func apply(_ theme: ProSlide?, to slide: ProSlide) -> ProSlide {
        guard let theme else { return slide }
        var spots = theme.elements.filter { $0.rtf != nil }
        let source = slide.elements
        var match: [Int: ProElement] = [:]
        // 1. Same name, in any order.
        for (i, e) in source.enumerated() where e.rtf != nil && !e.name.isEmpty {
            if let j = spots.firstIndex(where: { $0.name.caseInsensitiveCompare(e.name) == .orderedSame }) { match[i] = spots.remove(at: j) }
        }
        // 2. Others take the remaining places, most prominent first.
        spots.sort { prominence($0, theme.size) > prominence($1, theme.size) }
        for (i, e) in source.enumerated() where e.rtf != nil && match[i] == nil && !spots.isEmpty { match[i] = spots.removeFirst() }
        var out = slide
        out.size = theme.size
        let kx = theme.size.width / max(slide.size.width, 1), ky = theme.size.height / max(slide.size.height, 1)
        // Theme shapes come first, so they sit behind the words.
        out.elements = theme.elements.filter { $0.rtf == nil } + source.enumerated().map { i, e in
            guard let t = match[i] else { // 3. No place left: keeps its own look and position.
                var e = e; let f = e.frame
                e.frame = ProRect(f.x * kx, f.y * ky, f.width * kx, f.height * ky)
                return e
            }
            var r = t
            r.id = e.id; r.name = e.name
            r.rtf = restyle(RichText.parse(e.rtf), like: RichText.parse(t.rtf)).rtfData
            if e.raw.has(6) { r.raw.set(6, messages: e.raw.messages(6)) } // live text and visibility stay with the slide
            return r
        }
        return out
    }
    private static func prominence(_ e: ProElement, _ canvas: ProSize) -> Double {
        let f = e.frame
        let w = max(0, min(f.x + f.width, canvas.width) - max(f.x, 0)), h = max(0, min(f.y + f.height, canvas.height) - max(f.y, 0))
        return w * h
    }
    /// Theme attributes everywhere, except where a part of the text differs from the rest of its own box.
    public static func restyle(_ text: NSAttributedString, like theme: NSAttributedString) -> NSAttributedString {
        let base: [NSAttributedString.Key: Any] = theme.length > 0 ? theme.attributes(at: 0, effectiveRange: nil) : RichText.attributes(font: "Helvetica Neue", size: 80, color: .white)
        let out = NSMutableAttributedString(string: text.string, attributes: base)
        var colors: [ProColor: Int] = [:], traits: [NSFontTraitMask: Int] = [:], underline: [Int: Int] = [:]
        struct Run { var range: NSRange; var color: ProColor; var trait: NSFontTraitMask; var underline: Int }
        var runs: [Run] = []
        text.enumerateAttributes(in: text.fullRange) { a, r, _ in
            let blank = (text.string as NSString).substring(with: r).allSatisfy(\.isWhitespace)
            let run = Run(range: r, color: ProColor(a[.foregroundColor] as? NSColor ?? .black),
                          trait: (a[.font] as? NSFont).map { NSFontManager.shared.traits(of: $0).intersection([.boldFontMask, .italicFontMask]) } ?? [], underline: a[.underlineStyle] as? Int ?? 0)
            guard !blank else { return }
            runs.append(run)
            colors[run.color, default: 0] += r.length; traits[run.trait, default: 0] += r.length; underline[run.underline, default: 0] += r.length
        }
        func common<K: Hashable>(_ d: [K: Int]) -> K? { d.max { $0.value < $1.value }?.key }
        let mainColor = common(colors), mainTrait = common(traits), mainUnderline = common(underline)
        for run in runs {
            if run.color != mainColor { out.addAttribute(.foregroundColor, value: run.color.ns, range: run.range) }
            if run.trait != mainTrait, let f = base[.font] as? NSFont { out.addAttribute(.font, value: NSFontManager.shared.convert(f, toHaveTrait: run.trait), range: run.range) }
            if run.underline != mainUnderline { out.addAttribute(.underlineStyle, value: run.underline, range: run.range) }
        }
        return out
    }
}
extension NSFontTraitMask: @retroactive Hashable {}
