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
    /// RTF for a `.pro` file. Keeps the names of fonts that are not installed here.
    var rtfData: Data? { RichText.encode(self) }
}
/// Styles RTF cannot hold. Files keep them next to the RTF, by character range; `RichText.styled` and `store` translate.
public extension NSAttributedString.Key {
    /// `ProElement.Capitalization` raw value.
    static let proCaps = NSAttributedString.Key("AmvonCapitals")
    /// `ProTextFill`; without it the text has its foreground colour.
    static let proFill = NSAttributedString.Key("AmvonTextFill")
    /// Name of the font the file asks for when it is not installed on this Mac.
    static let proMissingFont = NSAttributedString.Key("AmvonMissingFont")
    /// Other stored range attributes, kept as they are: encoded value by field number.
    static func proCustom(_ n: Int) -> NSAttributedString.Key { NSAttributedString.Key("AmvonCustom\(n)") }
}
public enum ProTextFill: Hashable, Sendable {
    /// `acrossSlide` stretches the gradient over the whole slide instead of the text.
    case gradient(ProGradient, acrossSlide: Bool)
    case cutOut
    /// Encoded picture.
    case media(Data)
    /// Encoded effect this app keeps but does not draw.
    case other(Data)
}

public enum RichText {
    private final class Key: NSObject {
        let data: Data; private let h: Int
        // Data's own hash looks only at the first bytes, which are the same in all RTF.
        init(_ d: Data) { data = d; var x = Hasher(); d.withUnsafeBytes { x.combine(bytes: $0) }; h = x.finalize() }
        override var hash: Int { h }
        override func isEqual(_ o: Any?) -> Bool { (o as? Key).map { $0.h == h && $0.data == data } ?? false }
    }
    private static func newCache() -> NSCache<Key, NSAttributedString> { let c = NSCache<Key, NSAttributedString>(); c.countLimit = 4000; return c }
    private static let parsed = newCache(), styles = newCache()

    /// The text as stored, without styles kept outside the RTF. List markers are not part of the text; `display` adds them.
    public static func parse(_ rtf: Data?) -> NSAttributedString {
        guard let rtf, !rtf.isEmpty else { return NSAttributedString() }
        let key = Key(rtf)
        if let hit = parsed.object(forKey: key) { return hit }
        let s = decode(rtf)
        parsed.setObject(s, forKey: key)
        return s
    }
    public static func plain(_ e: ProElement) -> String { parse(e.rtf).string }

    public static func attributes(font: String, size: Double, color: ProColor, alignment: ProElement.Alignment = .center) -> [NSAttributedString.Key: Any] {
        let p = NSMutableParagraphStyle(); p.alignment = alignment.ns
        return [.font: NSFont(name: font, size: size) ?? .systemFont(ofSize: size), .foregroundColor: color.ns, .paragraphStyle: p]
    }

    // MARK: RTF
    /// Fonts nobody sets lyrics in, without bold or italic faces. They stand in for missing fonts while AppKit reads or writes RTF, because it would silently replace the name.
    private static let stand: [String] = ["Zapfino", "Herculanum", "Chalkduster", "Luminari-Regular", "Papyrus"].filter { NSFont(name: $0, size: 12) != nil }
    private static let fontNames = try! NSRegularExpression(pattern: "(\\\\f\\d+(?:\\\\[a-z]+-?\\d*)*) ([^;\\\\{}]+);")

    static func decode(_ rtf: Data) -> NSAttributedString {
        var source = rtf, missing: [String: String] = [:]
        if let text = String(data: rtf, encoding: .isoLatin1), let start = text.range(of: "{\\fonttbl"), let end = text.range(of: "{\\colortbl", range: start.upperBound..<text.endIndex) ?? text.range(of: "\n", range: start.upperBound..<text.endIndex) {
            let table = String(text[start.lowerBound..<end.lowerBound]), n = table as NSString
            let names = fontNames.matches(in: table, range: NSRange(location: 0, length: n.length)).map { ($0.range(at: 2), n.substring(with: $0.range(at: 2))) }
            var free = stand.filter { s in !names.contains { $0.1.hasPrefix(s) } }
            let out = NSMutableString(string: table)
            for (range, name) in names.reversed() where !name.hasPrefix(".") && NSFont(name: name, size: 12) == nil && !free.isEmpty {
                let s = missing.first { $0.value == name }?.key ?? free.removeFirst()
                missing[s] = name; out.replaceCharacters(in: range, with: s)
            }
            if !missing.isEmpty, let d = text.replacingCharacters(in: start.lowerBound..<end.lowerBound, with: out as String).data(using: .isoLatin1) { source = d }
        }
        guard let read = NSAttributedString(rtf: source, documentAttributes: nil) else { return NSAttributedString() }
        let m = NSMutableAttributedString(attributedString: read)
        if !missing.isEmpty {
            read.enumerateAttribute(.font, in: read.fullRange) { v, r, _ in
                guard let f = v as? NSFont, let name = missing[f.fontName] else { return }
                m.addAttribute(.proMissingFont, value: name, range: r)
                m.addAttribute(.font, value: substitute(name, size: f.pointSize), range: r)
            }
        }
        // Older systems return list markers as text, newer ones do not.
        for r in paragraphs(m).reversed() where hasList(m, r) {
            let mark = (m.string as NSString).range(of: "^\\t[^\\t\\n]*\\t", options: .regularExpression, range: r)
            if mark.location != NSNotFound { m.deleteCharacters(in: mark) }
        }
        return m
    }
    private static func substitute(_ name: String, size: Double) -> NSFont {
        let low = name.lowercased(), base = NSFont(name: "Helvetica Neue", size: size) ?? .systemFont(ofSize: size)
        var t: NSFontTraitMask = []
        if low.contains("bold") || low.contains("black") || low.contains("heavy") { t.insert(.boldFontMask) }
        if low.contains("italic") || low.contains("oblique") { t.insert(.italicFontMask) }
        return t.isEmpty ? base : NSFontManager.shared.convert(base, toHaveTrait: t)
    }
    static func encode(_ s: NSAttributedString) -> Data? {
        let m = NSMutableAttributedString(attributedString: withListMarkers(s))
        var names: [String: String] = [:]
        m.enumerateAttribute(.proMissingFont, in: m.fullRange) { v, r, _ in
            guard let name = v as? String else { return }
            guard let s = names.first(where: { $0.value == name })?.key ?? stand.first(where: { names[$0] == nil }) else { return }
            names[s] = name
            m.enumerateAttribute(.font, in: r) { f, q, _ in if let g = NSFont(name: s, size: (f as? NSFont)?.pointSize ?? 80) { m.addAttribute(.font, value: g, range: q) } }
        }
        guard let d = m.rtf(from: m.fullRange, documentAttributes: [:]) else { return nil }
        guard !names.isEmpty, var text = String(data: d, encoding: .isoLatin1) else { return d }
        for (s, name) in names { if let r = text.range(of: " \(s);") { text.replaceSubrange(r, with: " \(name);") } }
        return text.data(using: .isoLatin1) ?? d
    }

    // MARK: Lists
    static func paragraphs(_ s: NSAttributedString) -> [NSRange] {
        var out: [NSRange] = []; let n = s.string as NSString; var i = 0
        while i < n.length { let r = n.paragraphRange(for: NSRange(location: i, length: 0)); out.append(r); i = NSMaxRange(r) }
        return out
    }
    private static func list(_ s: NSAttributedString, _ r: NSRange) -> NSTextList? { r.length > 0 ? (s.attribute(.paragraphStyle, at: r.location, effectiveRange: nil) as? NSParagraphStyle)?.textLists.last : nil }
    static func hasList(_ s: NSAttributedString, _ r: NSRange) -> Bool { list(s, r) != nil }
    static func withListMarkers(_ s: NSAttributedString) -> NSAttributedString {
        let all = paragraphs(s)
        guard all.contains(where: { hasList(s, $0) }) else { return s }
        let m = NSMutableAttributedString(attributedString: s)
        var number = 0, marks: [(Int, String)] = []
        for r in all {
            guard let l = list(s, r) else { number = 0; continue }
            marks.append((r.location, "\t\(l.marker(forItemNumber: max(1, l.startingItemNumber) + number))\t")); number += 1
        }
        for (at, mark) in marks.reversed() { m.insert(NSAttributedString(string: mark, attributes: s.attributes(at: at, effectiveRange: nil)), at: at) }
        return m
    }

    // MARK: Styles kept outside the RTF
    /// The stored text with capitals, gradients and other range styles attached under the `pro…` keys.
    public static func styled(_ e: ProElement) -> NSAttributedString {
        let s = parse(e.rtf)
        guard s.length > 0, let block = e.raw.message(1)?.data(13), let a = e.raw.at(1, 13, 3) else { return s }
        let customs = a.messages(13)
        guard !customs.isEmpty || a.has(2) || [14, 16, 17, 18].contains(where: a.has) else { return s }
        let key = Key(block)
        if let hit = styles.object(forKey: key) { return hit }
        let m = NSMutableAttributedString(attributedString: s)
        var hasFill = false
        for c in customs {
            let from = min(max(0, c.message(1)?.int(1) ?? 0), m.length), to = min(max(from, c.message(1)?.int(2) ?? 0), m.length), r = NSRange(location: from, length: to - from)
            guard r.length > 0, let f = c.fields.first(where: { $0.number != 1 }) else { continue }
            switch f.number {
            case 2: if let v = c.int(2), v != 0 { m.addAttribute(.proCaps, value: v, range: r) }
            case 5, 8, 9, 10: hasFill = true; if let v = fill(c, gradient: 5, cutOut: 8, media: 9, other: 10) { m.addAttribute(.proFill, value: v, range: r) }
            default: var one = WireMessage(); one.fields = [f]; m.addAttribute(.proCustom(f.number), value: one.encoded(), range: r)
            }
        }
        // Capitals of the whole object count only for text typed into an empty box: ProPresenter ignores them once there are words.
        if !hasFill, let v = wholeFill(e) { m.addAttribute(.proFill, value: v, range: m.fullRange) }
        styles.setObject(m, forKey: key)
        return m
    }
    private static func fill(_ m: WireMessage, gradient: Int, cutOut: Int, media: Int, other: Int) -> ProTextFill? {
        if let g = m.message(gradient) { return .gradient(ProGradient(raw: g.message(1) ?? WireMessage()), acrossSlide: g.bool(2)) }
        if m.has(cutOut) { return .cutOut }
        if let d = m.message(media)?.data(1) { return .media(d) }
        return m.data(other).map(ProTextFill.other)
    }
    public static func wholeFill(_ e: ProElement) -> ProTextFill? { e.raw.at(1, 13, 3).flatMap { fill($0, gradient: 14, cutOut: 16, media: 17, other: 18) } }
    private static func write(_ f: ProTextFill, _ m: inout WireMessage, gradient: Int, cutOut: Int, media: Int, other: Int) {
        switch f {
        case .gradient(let g, let all): m.edit([gradient]) { $0.set(1, message: g.raw(over: $0.message(1))); $0.set(2, bool: all) }
        case .cutOut: m.set(cutOut, message: WireMessage())
        case .media(let d): m.edit([media]) { $0.set(1, .bytes(d)) }
        case .other(let d): m.set(other, .bytes(d))
        }
    }
    /// How text typed into an empty box looks.
    public static func baseAttributes(_ e: ProElement) -> [NSAttributedString.Key: Any] {
        let s = styled(e)
        if s.length > 0 { return s.attributes(at: 0, effectiveRange: nil) }
        guard let a = e.raw.at(1, 13, 3) else { return attributes(font: "Helvetica Neue", size: 80, color: .white) }
        let name = e.fontName ?? "Helvetica Neue", size = e.fontSize ?? 80, font = NSFont(name: name, size: size)
        var out = attributes(font: name, size: size, color: e.textColor ?? .white, alignment: e.alignment ?? .left)
        if font == nil { out[.font] = substitute(name, size: size); out[.proMissingFont] = name }
        if let p = a.message(6), let q = (out[.paragraphStyle] as? NSParagraphStyle)?.mutableCopy() as? NSMutableParagraphStyle {
            q.firstLineHeadIndent = p.double(2) ?? 0; q.headIndent = p.double(3) ?? 0; q.tailIndent = p.double(4) ?? 0; q.lineHeightMultiple = p.double(5) ?? 0; q.maximumLineHeight = p.double(6) ?? 0; q.minimumLineHeight = p.double(7) ?? 0
            q.lineSpacing = p.double(8) ?? 0; q.paragraphSpacing = p.double(9) ?? 0; q.paragraphSpacingBefore = p.double(10) ?? 0
            out[.paragraphStyle] = q
        }
        if let k = a.double(7), k != 0 { out[.kern] = k }
        if let u = underline(a.message(4)) { out[.underlineStyle] = u }
        if let u = underline(a.message(9)) { out[.strikethroughStyle] = u }
        if let w = a.double(11), w != 0 { out[.strokeWidth] = w; out[.strokeColor] = a.message(12).map { ProColor(raw: $0).ns } ?? .black }
        if e.capitalization != .none { out[.proCaps] = e.capitalization.rawValue }
        if let f = wholeFill(e) { out[.proFill] = f }
        return out
    }
    private static func underline(_ m: WireMessage?) -> Int? {
        guard let m, let style = m.int(1), style > 0 else { return nil }
        return (style == 2 ? NSUnderlineStyle.thick : style == 3 ? .double : .single).rawValue | (m.int(2) ?? 0) << 8 | (m.bool(3) ? NSUnderlineStyle.byWord.rawValue : 0)
    }
    private static func write(underline v: Int, _ m: inout WireMessage) {
        let weight = v & 0xF
        m.setNonZero(1, weight == 0 ? 0 : weight == 9 ? 3 : weight == 2 ? 2 : 1); m.setNonZero(2, weight == 0 ? 0 : v >> 8 & 7); m.set(3, bool: v & NSUnderlineStyle.byWord.rawValue != 0)
    }
    /// Puts text into an object: the RTF, the stored attributes that describe it, and range styles, all in agreement.
    /// An empty text keeps the object's style, or takes `emptyStyle`.
    public static func store(_ s: NSAttributedString, in e: inout ProElement, emptyStyle: [NSAttributedString.Key: Any]? = nil) {
        e.rtf = encode(s)
        guard let a = s.length > 0 ? s.attributes(at: 0, effectiveRange: nil) : emptyStyle else { e.raw.edit([1, 13, 3]) { $0.set(13, nil) }; return }
        e.raw.edit([1, 13, 3]) { m in
            if let f = a[.font] as? NSFont {
                m.edit([1]) { o in
                    let traits = f.fontDescriptor.symbolicTraits, name = a[.proMissingFont] as? String ?? f.fontName
                    if o.string(1) != name { o.set(1, string: name); o.set(9, string: a[.proMissingFont] as? String ?? f.familyName); o.set(10, string: a[.proMissingFont] == nil ? f.fontDescriptor.object(forKey: .face) as? String : nil) }
                    o.set(2, double: f.pointSize); o.set(4, bool: traits.contains(.italic)); o.set(8, bool: traits.contains(.bold))
                }
            }
            m.setNonZero(2, a[.proCaps] as? Int ?? 0)
            for n in [3, 14, 16, 17, 18] where n != 14 || !(a[.proFill] is ProTextFill) { m.set(n, nil) }
            if let f = a[.proFill] as? ProTextFill { if case .gradient = f {} else { m.set(14, nil) }; write(f, &m, gradient: 14, cutOut: 16, media: 17, other: 18) }
            else { m.set(3, message: ProColor(a[.foregroundColor] as? NSColor ?? .black).raw) }
            m.edit([4]) { write(underline: a[.underlineStyle] as? Int ?? 0, &$0) }; m.edit([9]) { write(underline: a[.strikethroughStyle] as? Int ?? 0, &$0) }
            m.set(5, message: (a[.underlineColor] as? NSColor).map { ProColor($0).raw }); m.set(10, message: (a[.strikethroughColor] as? NSColor).map { ProColor($0).raw })
            m.edit([6]) { write(paragraph: a[.paragraphStyle] as? NSParagraphStyle ?? .default, &$0) }
            m.setNonZero(7, a[.kern] as? Double ?? 0); m.setNonZero(8, a[.superscript] as? Int ?? 0)
            m.setNonZero(11, a[.strokeWidth] as? Double ?? 0)
            if let c = a[.strokeColor] as? NSColor { m.set(12, message: ProColor(c).raw) }
            m.set(15, message: (a[.backgroundColor] as? NSColor).map { ProColor($0).raw })
            m.set(13, messages: customs(s))
        }
    }
    private static func write(paragraph p: NSParagraphStyle, _ m: inout WireMessage) {
        m.set(1, int: ProElement.Alignment(p.alignment).rawValue); if p.alignment == .left { m.set(1, nil) }
        m.setNonZero(2, p.firstLineHeadIndent); m.setNonZero(3, p.headIndent); m.setNonZero(4, p.tailIndent); m.set(5, double: p.lineHeightMultiple == 0 ? 1 : p.lineHeightMultiple)
        m.setNonZero(6, p.maximumLineHeight); if p.minimumLineHeight != 0 || m.has(7) { m.setNonZero(7, p.minimumLineHeight) }
        m.setNonZero(8, p.lineSpacing); m.setNonZero(9, p.paragraphSpacing); m.setNonZero(10, p.paragraphSpacingBefore)
        let kinds: [(NSTextList.MarkerFormat, Int)] = listFormats
        m.edit([13]) { l in
            guard let t = p.textLists.last else { l = WireMessage(); return }
            let format = t.markerFormat.rawValue, core = kinds.first { format.contains($0.0.rawValue) }
            let parts = core.map { format.components(separatedBy: $0.0.rawValue) } ?? ["", ""]
            l.set(1, bool: true); l.setNonZero(2, core?.1 ?? 4); l.set(3, string: parts[0].isEmpty ? nil : parts[0]); l.set(4, string: parts.count < 2 || parts[1].isEmpty ? nil : parts[1]); l.set(5, int: max(1, t.startingItemNumber))
        }
        m.set(14, messages: p.textLists.isEmpty ? [] : [m.message(13) ?? WireMessage()])
    }
    /// Marker formats with the numbers files use for them.
    public static let listFormats: [(NSTextList.MarkerFormat, Int)] = [(.box, 0), (.check, 1), (.circle, 2), (.diamond, 3), (.disc, 4), (.hyphen, 5), (.square, 6), (.decimal, 7), (.lowercaseAlpha, 8), (.uppercaseAlpha, 9), (.lowercaseRoman, 10), (.uppercaseRoman, 11)]
    private static func customs(_ s: NSAttributedString) -> [WireMessage] {
        var out: [WireMessage] = []
        func add(_ r: NSRange, _ f: (inout WireMessage) -> Void) {
            var m = WireMessage(), range = WireMessage()
            range.setNonZero(1, r.location); range.setNonZero(2, NSMaxRange(r)); m.set(1, message: range); f(&m); out.append(m)
        }
        s.enumerateAttribute(.proCaps, in: s.fullRange) { v, r, _ in if let v = v as? Int, v != 0 { add(r) { $0.set(2, int: v) } } }
        s.enumerateAttribute(.proFill, in: s.fullRange) { v, r, _ in if let v = v as? ProTextFill { add(r) { write(v, &$0, gradient: 5, cutOut: 8, media: 9, other: 10) } } }
        for n in [3, 4, 6, 7, 11, 12, 13, 14] {
            s.enumerateAttribute(.proCustom(n), in: s.fullRange) { v, r, _ in if let d = v as? Data, let one = try? WireMessage(data: d) { add(r) { $0.fields += one.fields } } }
        }
        return out
    }

    // MARK: Display
    /// Text as it appears on screen: capitals, line transform, list markers. Stored text is never changed by any of them.
    public static func display(_ e: ProElement, override: NSAttributedString? = nil) -> NSAttributedString {
        var s = styled(e)
        if let override {
            let m = NSMutableAttributedString(attributedString: override)
            if e.capitalization != .none { m.addAttribute(.proCaps, value: e.capitalization.rawValue, range: m.fullRange) }
            if let f = wholeFill(e) { m.addAttribute(.proFill, value: f, range: m.fullRange) }
            s = m
        }
        s = capitalized(s)
        switch e.lineTransform {
        case .none: break
        case .singleLine: s = replacing(s, "[\\r\\n\\u{2028}\\u{2029}]+", " ")
        case .replaceReturns: s = replacing(s, "[\\r\\n\\u{2028}\\u{2029}]+", NSRegularExpression.escapedTemplate(for: e.lineDelimiter))
        case .wordPerLine: s = replacing(s, "\\s+", "\n")
        case .characterPerLine: s = replacing(replacing(s, "\\s+", ""), "(?<=.)(?=.)", "\n")
        }
        return withListMarkers(s)
    }
    static func capitalized(_ s: NSAttributedString) -> NSAttributedString {
        var parts: [(NSRange, ProElement.Capitalization)] = []
        s.enumerateAttribute(.proCaps, in: s.fullRange) { v, r, _ in if let c = (v as? Int).flatMap(ProElement.Capitalization.init(rawValue:)), c != .none { parts.append((r, c)) } }
        guard !parts.isEmpty else { return s }
        let m = NSMutableAttributedString(attributedString: s)
        for (r, c) in parts.reversed() { m.replaceCharacters(in: r, with: capitalized(s.attributedSubstring(from: r), c)) }
        return m
    }
    private static let minorWords: Set<String> = ["a", "an", "and", "as", "at", "but", "by", "for", "in", "nor", "of", "on", "or", "the", "to", "up", "и", "а", "но", "в", "во", "на", "с", "со", "к", "о", "об", "от", "по", "за", "из", "у", "և", "ու"]
    static func capitalized(_ s: NSAttributedString, _ c: ProElement.Capitalization) -> NSAttributedString {
        switch c {
        case .none: return s
        case .allCaps: return mapRuns(s) { $0.uppercased() }
        case .smallCaps:
            let out = NSMutableAttributedString()
            s.enumerateAttributes(in: s.fullRange) { a, r, _ in
                (s.string as NSString).enumerateSubstrings(in: r, options: .byComposedCharacterSequences) { ch, _, _, _ in
                    guard let ch else { return }
                    var a = a; let up = ch.uppercased()
                    if up != ch, let f = a[.font] as? NSFont { a[.font] = NSFont(descriptor: f.fontDescriptor, size: f.pointSize * 0.78) ?? f }
                    out.append(NSAttributedString(string: up, attributes: a))
                }
            }
            return out
        case .title, .start:
            let m = NSMutableAttributedString(attributedString: s)
            var ranges: [NSRange] = []
            (s.string as NSString).enumerateSubstrings(in: s.fullRange, options: .byWords) { w, r, _, _ in
                if c == .start || ranges.isEmpty || !minorWords.contains((w ?? "").lowercased()) { ranges.append(r) }
            }
            for r in ranges.reversed() where r.length > 0 {
                let first = (m.string as NSString).rangeOfComposedCharacterSequence(at: r.location)
                m.replaceCharacters(in: first, with: (m.string as NSString).substring(with: first).capitalized)
            }
            return m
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
    public static func scaled(_ s: NSAttributedString, by k: Double) -> NSAttributedString {
        guard k != 1 else { return s }
        let m = NSMutableAttributedString(attributedString: s)
        s.enumerateAttributes(in: s.fullRange) { a, r, _ in
            if let f = a[.font] as? NSFont, let g = NSFont(descriptor: f.fontDescriptor, size: f.pointSize * k) { m.addAttribute(.font, value: g, range: r) }
            if let p = (a[.paragraphStyle] as? NSParagraphStyle)?.mutableCopy() as? NSMutableParagraphStyle {
                p.minimumLineHeight *= k; p.maximumLineHeight *= k; p.lineSpacing *= k; p.paragraphSpacing *= k; p.paragraphSpacingBefore *= k
                p.headIndent *= k; p.firstLineHeadIndent *= k; p.tailIndent *= k; p.defaultTabInterval *= k
                if !p.textLists.isEmpty { p.tabStops = p.tabStops.map { NSTextTab(textAlignment: $0.alignment, location: $0.location * k) } }
                m.addAttribute(.paragraphStyle, value: p, range: r)
            }
            if let v = a[.kern] as? Double { m.addAttribute(.kern, value: v * k, range: r) }
            if let v = a[.baselineOffset] as? Double { m.addAttribute(.baselineOffset, value: v * k, range: r) }
        }
        return m
    }
    /// The size of the biggest letters.
    public static func biggest(_ s: NSAttributedString) -> Double {
        var out = 0.0; s.enumerateAttribute(.font, in: s.fullRange) { f, _, _ in out = max(out, (f as? NSFont)?.pointSize ?? 12) }; return max(out, 1)
    }
    public static func height(_ s: NSAttributedString, width: Double) -> Double {
        s.length == 0 ? 0 : s.boundingRect(with: CGSize(width: width, height: .greatestFiniteMagnitude), options: [.usesLineFragmentOrigin, .usesFontLeading]).height
    }
    /// Applies the box's scaling mode. The result may be taller than `size` when scaling is off; callers clip.
    public static func fitted(_ s: NSAttributedString, size: ProSize, mode: ProElement.Scaling) -> NSAttributedString { scaled(s, by: fitScale(s, size: size, mode: mode)) }
    /// How much the scaling mode enlarges or reduces the text; 1 leaves it alone.
    /// `atLeast`: the text gets no smaller than this, even if it does not fit then.
    public static func fitScale(_ s: NSAttributedString, size: ProSize, mode: ProElement.Scaling, atLeast: Double = 0) -> Double {
        guard s.length > 0, size.width > 1, size.height > 1, mode != .none, mode != .container else { return 1 }
        func fits(_ k: Double) -> Bool {
            let t = scaled(s, by: k)
            guard height(t, width: size.width) <= size.height else { return false }
            let longest = t.string.components(separatedBy: .whitespacesAndNewlines).max { $0.count < $1.count } ?? ""
            let r = (t.string as NSString).range(of: longest)
            return r.length == 0 || t.attributedSubstring(from: r).size().width <= size.width
        }
        var lo = 0.05, hi = 1.0
        if fits(1) {
            guard mode != .fontDown else { return 1 }
            lo = 1; hi = 2
            while hi < 40, fits(hi) { lo = hi; hi *= 2 }
        } else if mode == .fontUp || atLeast >= 1 { return 1 } else if atLeast > lo {
            guard fits(atLeast) else { return atLeast }
            lo = atLeast
        }
        for _ in 0..<10 { let k = (lo + hi) / 2; if fits(k) { lo = k } else { hi = k } }
        return lo
    }
    /// True when the text does not fit its box and will be cut off.
    public static func overflows(_ e: ProElement) -> Bool {
        guard e.rtf != nil, e.textScaling == .none || e.textScaling == .fontUp || (e.textScaling == .fontDown && e.smallestText != nil), !e.scroller.isEnabled else { return false }
        let l = TextLayout(e)
        return l.height > l.area.height + 1
    }
}

/// Where the words of an object end up. The renderer and the editor's text field share it, so typing happens in place.
public struct TextLayout {
    /// Text as drawn, after capitals, transforms and scaling.
    public let text: NSAttributedString
    /// The object's box; taller than stored when it grows with its text.
    public let frame: CGRect
    /// The box without its margins.
    public let area: CGRect
    public let height: Double
    public let top: Double
    /// What the box's scaling mode did to the stored sizes.
    public let scale: Double
    public init(_ e: ProElement, override: NSAttributedString? = nil) {
        var f = CGRect(x: e.frame.x, y: e.frame.y, width: e.frame.width, height: e.frame.height)
        let m = e.margins, s = e.scroller
        func inner() -> CGRect { CGRect(x: f.minX + m.left, y: f.minY + m.top, width: max(1, f.width - m.left - m.right), height: max(1, f.height - m.top - m.bottom)) }
        var a = inner()
        let shown = RichText.display(e, override: override), k = RichText.fitScale(shown, size: ProSize(a.width, a.height), mode: e.textScaling, atLeast: e.smallestText.map { $0 / RichText.biggest(shown) } ?? 0), t = RichText.scaled(shown, by: k)
        if s.isEnabled, s.direction == .left || s.direction == .right { a.size.width = max(a.width, ceil(t.boundingRect(with: CGSize(width: 1e6, height: 1e6), options: [.usesLineFragmentOrigin, .usesFontLeading]).width) + 1) }
        let h = RichText.height(t, width: a.width)
        if e.textScaling == .container { f.size.height = max(f.height, h + m.top + m.bottom); a.size.height = max(1, f.height - m.top - m.bottom) }
        text = t; frame = f; area = a; height = h; scale = k
        top = switch e.verticalAlignment { case .top: a.minY; case .middle: a.midY - h / 2; case .bottom: a.maxY - h }
    }
    /// The space each line of words takes, without empty lines.
    public func lines() -> [CGRect] {
        guard text.length > 0 else { return [] }
        let storage = NSTextStorage(attributedString: text), manager = NSLayoutManager(), box = NSTextContainer(size: CGSize(width: area.width, height: 1e6))
        box.lineFragmentPadding = 0; manager.usesFontLeading = true; manager.addTextContainer(box); storage.addLayoutManager(manager)
        var out: [CGRect] = []; let s = text.string as NSString
        manager.enumerateLineFragments(forGlyphRange: manager.glyphRange(for: box)) { _, used, _, glyphs, _ in
            let r = manager.characterRange(forGlyphRange: glyphs, actualGlyphRange: nil)
            guard !s.substring(with: r).trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { return }
            out.append(used.offsetBy(dx: area.minX, dy: top))
        }
        return out
    }
}
public extension ProElement.Alignment {
    var ns: NSTextAlignment { switch self { case .left: .left; case .right: .right; case .center: .center; case .justified: .justified; case .natural: .natural } }
    init(_ a: NSTextAlignment) { switch a { case .left: self = .left; case .right: self = .right; case .center: self = .center; case .justified: self = .justified; default: self = .natural } }
}

/// The "common style": shows any slide in the look of a theme slide without touching the song file. Rules: SPEC.md 10b.
public enum Theming {
    public static func apply(_ theme: ProSlide?, to slide: ProSlide) -> ProSlide {
        guard let theme else { return slide }
        var spots = theme.elements.filter(\.isTextBox)
        // Shapes that came with an earlier theme give way to this one.
        let source = slide.elements.filter { ($0.raw.int(4) ?? 0) & 3 != 1 || $0.isTextBox }
        var match: [Int: ProElement] = [:]
        // 1. Same name, in any order.
        for (i, e) in source.enumerated() where e.isTextBox && !e.name.isEmpty {
            if let j = spots.firstIndex(where: { $0.name.caseInsensitiveCompare(e.name) == .orderedSame }) { match[i] = spots.remove(at: j) }
        }
        // 2. Others take the remaining places, most prominent first.
        spots.sort { prominence($0, theme.size) > prominence($1, theme.size) }
        for (i, e) in source.enumerated() where e.isTextBox && match[i] == nil && !spots.isEmpty { match[i] = spots.removeFirst() }
        var out = slide
        out.size = theme.size
        let kx = theme.size.width / max(slide.size.width, 1), ky = theme.size.height / max(slide.size.height, 1)
        // Theme shapes come first, so they sit behind the words.
        out.elements = theme.elements.filter { !$0.isTextBox } + source.enumerated().map { i, e in
            guard let t = match[i] else { // 3. No place left: keeps its own look and position.
                var e = e; let f = e.frame
                e.frame = ProRect(f.x * kx, f.y * ky, f.width * kx, f.height * ky)
                return e
            }
            // The object itself stays: identity, live text, visibility and anything unfamiliar belong to the slide.
            var r = e
            r.adoptStyle(of: t)
            return r
        }
        if !(theme.buildOrder.isEmpty && slide.buildOrder.isEmpty) {
            let live = Set(out.elements.flatMap { [$0.buildIn?.id, $0.buildOut?.id].compactMap { $0 } }), order = theme.buildOrder.filter(live.contains)
            out.buildOrder = order + slide.buildOrder.filter { live.contains($0) && !order.contains($0) }
        }
        return out
    }
    /// Like `apply`, for words of any length, as Bible verses are. They get smaller until they fit, and take a place that people see:
    /// a style may keep a text box outside the picture to hide the second language of songs. Texts without a place of their own share the first one.
    public static func fit(_ theme: ProSlide?, to slide: ProSlide) -> ProSlide {
        guard var theme else { return slide }
        let canvas = theme.size, boxes = theme.elements.filter(\.isTextBox), seen = Set(boxes.filter { !$0.isHidden && prominence($0, canvas) > $0.frame.width * $0.frame.height / 2 }.map(\.id))
        guard !seen.isEmpty else { return apply(theme, to: slide) }
        theme.elements.removeAll { $0.isTextBox && !seen.contains($0.id) }
        var out = apply(theme, to: slide)
        let texts = out.elements.indices.filter { out.elements[$0].isTextBox }
        if texts.count > seen.count, let best = theme.elements.filter(\.isTextBox).max(by: { prominence($0, canvas) < prominence($1, canvas) }) {
            let own = texts.map { out.elements[$0] }.compactMap { e in slide.elements.first { $0.id == e.id } }
            share(best, among: texts, across: own.count == 2 && own[0].frame.x + own[0].frame.width <= own[1].frame.x, in: &out)
        }
        shrink(texts, in: &out)
        return out
    }
    /// Several texts in one place: side by side, or one above the other with more room for the longer one.
    private static func share(_ best: ProElement, among texts: [Int], across: Bool, in out: inout ProSlide) {
        let places = parts(of: best.frame, for: texts.map { RichText.plain(out.elements[$0]).count }, across: across)
        for (i, f) in zip(texts, places) { out.elements[i].adoptStyle(of: best); out.elements[i].frame = f }
    }
    private static func parts(of f: ProRect, for letters: [Int], across: Bool) -> [ProRect] {
        guard letters.count > 1 else { return [f] }
        let gap = min(f.width, f.height) * 0.04, long = letters.map { Double(max(1, $0)) }, sum = long.reduce(0, +), share = long.map { max(0.14, $0 / sum) }, all = share.reduce(0, +), w = (f.width - gap) / 2
        var y = f.y
        return share.enumerated().map { k, s in
            let h = (f.height - gap * Double(letters.count - 1)) * s / all; defer { y += h + gap }
            return across ? ProRect(f.x + Double(k) * (w + gap), f.y, w, f.height) : ProRect(f.x, y, f.width, h)
        }
    }
    private static func shrink(_ texts: [Int], in out: inout ProSlide) {
        for i in texts {
            out.elements[i].smallestText = nil
            if out.elements[i].textScaling != .fontBoth { out.elements[i].textScaling = out.elements[i].textScaling == .fontUp ? .fontBoth : .fontDown }
        }
    }
    /// The names of the boxes in a look for Bible verses.
    public static let verse = "Verse", reference = "Reference"
    /// Tells how many times too high texts are for the box of the verse when the letters are as small as the look lets them be. Nil: the look has no such limit, everything fits.
    public static func excess(in look: ProSlide, across: Bool = false) -> (([String]) -> Double)? {
        guard let v = look.elements.first(where: { $0.isTextBox && $0.name == verse }), let least = TextFit(v).least else { return nil }
        let base = RichText.baseAttributes(v), m = v.margins, style = RichText.scaled(NSAttributedString(string: " ", attributes: base), by: least / Double((base[.font] as? NSFont)?.pointSize ?? 80)).attributes(at: 0, effectiveRange: nil)
        return { texts in
            let own = texts.filter { !$0.isEmpty }
            return zip(own, parts(of: v.frame, for: own.map(\.count), across: across && own.count == 2)).map { s, f in
                RichText.height(RichText.display(v, override: NSAttributedString(string: s, attributes: style)), width: max(1, f.width - m.left - m.right)) / max(1, f.height - m.top - m.bottom)
            }.max() ?? 0
        }
    }
    /// Bible verses in a look of their own: the reference goes to its box, all other words share the box of the verse. Shapes and background come from the look.
    public static func scripture(_ look: ProSlide, to slide: ProSlide) -> ProSlide {
        guard let v = look.elements.first(where: { $0.isTextBox && $0.name == verse }) else { return fit(look, to: slide) }
        var out = slide
        out.size = look.size; out.background = look.background; out.drawsBackground = look.drawsBackground
        out.elements = look.elements.filter { !$0.isTextBox } + slide.elements.filter { ($0.raw.int(4) ?? 0) & 3 != 1 || $0.isTextBox }
        let place = look.elements.first { $0.isTextBox && $0.name == reference }, texts = out.elements.indices.filter { out.elements[$0].isTextBox }, named = place == nil ? nil : texts.first { out.elements[$0].name == reference }
        let words = texts.filter { $0 != named }
        if let place, let named { out.elements[named].adoptStyle(of: place) }
        let own = words.compactMap { i in slide.elements.first { $0.id == out.elements[i].id } }
        share(v, among: words, across: own.count == 2 && own[0].frame.x + own[0].frame.width <= own[1].frame.x, in: &out)
        return out
    }
    static func words(_ e: ProElement, like t: ProElement, in r: inout ProElement) {
        let look = RichText.baseAttributes(t)
        RichText.store(restyle(RichText.parse(e.rtf), like: NSAttributedString(string: " ", attributes: look)), in: &r, emptyStyle: look)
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
            if run.color != mainColor { out.addAttribute(.foregroundColor, value: run.color.ns, range: run.range); out.removeAttribute(.proFill, range: run.range) }
            if run.trait != mainTrait, let f = base[.font] as? NSFont { out.addAttribute(.font, value: NSFontManager.shared.convert(f, toHaveTrait: run.trait), range: run.range) }
            if run.underline != mainUnderline { out.addAttribute(.underlineStyle, value: run.underline, range: run.range) }
        }
        return out
    }
}
extension NSFontTraitMask: @retroactive Hashable {}

public extension ProElement {
    /// Takes over how another object looks and moves, and with `place` where it stands. Words, name, identity, live links and unfamiliar data stay.
    mutating func adoptStyle(of t: ProElement, place: Bool = true) {
        let words = self
        raw.edit([1]) { g in
            let from = t.raw.message(1) ?? WireMessage()
            for n in place ? [3, 4, 5, 7, 8, 9, 10, 11, 12, 14, 15] : [5, 9, 10, 11, 12, 14] { g.set(n, from.values(n).last) }
            guard let text = from.message(13) else { return }
            g.edit([13]) { m in for n in [3, 4, 6, 7, 8, 9, 10, 11, 12, 50001] { m.set(n, text.values(n).last) } }
        }
        if place {
            raw.set(4, t.raw.values(4).last); raw.set(9, t.raw.values(9).last)
            buildIn = t.buildIn; buildOut = t.buildOut
        }
        if words.rtf != nil, t.rtf != nil { Theming.words(words, like: t, in: &self) }
    }
}
