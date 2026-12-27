import AppKit
import Core
import ProFormat
import Render

// The Mac app as the measure of the Windows one. Built and run by `tests/Render/mac/run`, only on a Mac that has the Mac app built.
//   read <file.rtf>…         what the Mac app reads in RTF, as JSON beside each file
//   check <file.rtf>…        the same, printed
//   samples <folder>         RTF with every style, written by the Mac itself
//   layouts <file.json>      where the words of objects end up
//   pictures <folder> <Unbounded.ttf>   what slides look like
//   themes <file.json>       slides in the look of others, and sizes that fill a box
//   styles <file.json>       objects with styles RTF cannot hold: what is read, shown and written again

func number(_ v: Double) -> Any { let r = (v * 1000).rounded() / 1000; return r == r.rounded() ? Int(r) as Any : r }
func color(_ c: Any?) -> Any { guard let c = c as? NSColor else { return NSNull() }; let p = ProColor(c); return [p.r, p.g, p.b, p.a].map(number) }
func dump(_ s: NSAttributedString) -> [String: Any] {
    var runs: [[String: Any]] = []
    s.enumerateAttributes(in: s.fullRange) { a, r, _ in
        let f = a[.font] as? NSFont ?? .systemFont(ofSize: 12), p = a[.paragraphStyle] as? NSParagraphStyle ?? .default
        var o: [String: Any] = ["length": r.length, "font": a[.proMissingFont] as? String ?? f.fontName, "size": number(f.pointSize), "color": color(a[.foregroundColor])]
        func put(_ k: String, _ v: Double) { if v != 0 { o[k] = number(v) } }
        put("kern", (a[.kern] as? NSNumber)?.doubleValue ?? 0); put("baseline", (a[.baselineOffset] as? NSNumber)?.doubleValue ?? 0); put("stroke", (a[.strokeWidth] as? NSNumber)?.doubleValue ?? 0)
        put("underline", Double(a[.underlineStyle] as? Int ?? 0)); put("strike", Double(a[.strikethroughStyle] as? Int ?? 0)); put("superscript", Double(a[.superscript] as? Int ?? 0))
        for (k, n) in [("strokeColor", NSAttributedString.Key.strokeColor), ("background", .backgroundColor), ("underlineColor", .underlineColor), ("strikeColor", .strikethroughColor)] where a[n] != nil { o[k] = color(a[n]) }
        if let c = a[.proCaps] as? Int { o["caps"] = c }
        switch a[.proFill] as? ProTextFill {
        case .gradient(let g, let all): o["fill"] = ["gradient", g.angle, all, g.stops.count] as [Any]
        case .cutOut: o["fill"] = ["cutOut"]
        case .media(let d): o["fill"] = ["media", d.base64EncodedString()]
        case .other(let d): o["fill"] = ["other", d.base64EncodedString()]
        case nil: break
        }
        var q: [String: Any] = ["alignment": ProElement.Alignment(p.alignment).rawValue]
        for (k, v) in [("first", p.firstLineHeadIndent), ("head", p.headIndent), ("tail", p.tailIndent), ("multiple", p.lineHeightMultiple), ("least", p.minimumLineHeight), ("most", p.maximumLineHeight), ("leading", p.lineSpacing), ("after", p.paragraphSpacing), ("before", p.paragraphSpacingBefore), ("interval", p.defaultTabInterval)] where v != 0 { q[k] = number(v) }
        if p.baseWritingDirection != .natural { q["direction"] = p.baseWritingDirection == .leftToRight ? 1 : 2 }
        if p.tabStops != NSParagraphStyle.default.tabStops { q["tabs"] = p.tabStops.map { [number($0.location), ($0.tabStopType == .decimalTabStopType) ? 3 : ProElement.Alignment($0.alignment).rawValue % 4] } }
        if let l = p.textLists.last { q["list"] = [l.markerFormat.rawValue, l.startingItemNumber] as [Any]; if p.textLists.count > 1 { q["level"] = p.textLists.count } }
        o["paragraph"] = q
        runs.append(o)
    }
    return ["text": s.string, "runs": runs]
}
func json(_ v: Any) -> String { String(data: try! JSONSerialization.data(withJSONObject: v, options: [.sortedKeys, .prettyPrinted, .withoutEscapingSlashes]), encoding: .utf8)! }
/// A list with one line for each thing in it.
func lines(_ v: [Any]) -> String { "[\n" + v.map { String(data: try! JSONSerialization.data(withJSONObject: $0, options: [.sortedKeys, .withoutEscapingSlashes]), encoding: .utf8)! }.joined(separator: ",\n") + "\n]\n" }
func bytes(_ path: String) -> Data { FileManager.default.contents(atPath: path) ?? Data() }

// Where letters are really drawn: written as a PDF and read back.
final class Scan { var ctm = CGAffineTransform.identity, stack: [CGAffineTransform] = [], tm = CGAffineTransform.identity, tlm = CGAffineTransform.identity, size = 1.0, out: [(x: Double, y: Double, n: Int, s: Double)] = [] }
func drawn(_ s: NSAttributedString, _ w: Double, _ height: Double = 4000, wide: Double = 5000) -> [(x: Double, y: Double, n: Int, s: Double)] {
    let data = NSMutableData(); var box = CGRect(x: 0, y: 0, width: wide, height: height)
    let ctx = CGContext(consumer: CGDataConsumer(data: data)!, mediaBox: &box, nil)!
    ctx.beginPDFPage(nil); ctx.translateBy(x: 0, y: height); ctx.scaleBy(x: 1, y: -1)
    NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: true)
    s.draw(with: CGRect(x: 0, y: 0, width: w, height: height), options: [.usesLineFragmentOrigin, .usesFontLeading])
    NSGraphicsContext.current = nil; ctx.endPDFPage(); ctx.closePDF()
    let page = CGPDFDocument(CGDataProvider(data: data)!)!.page(at: 1)!, t = CGPDFOperatorTableCreate()!, c = Scan()
    func num(_ s: CGPDFScannerRef) -> Double { var v: CGPDFReal = 0; CGPDFScannerPopNumber(s, &v); return Double(v) }
    CGPDFOperatorTableSetCallback(t, "q") { _, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); c.stack.append(c.ctm) }
    CGPDFOperatorTableSetCallback(t, "Q") { _, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); c.ctm = c.stack.popLast() ?? .identity }
    CGPDFOperatorTableSetCallback(t, "cm") { s, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); var v = [CGPDFReal](repeating: 0, count: 6); for k in (0..<6).reversed() { CGPDFScannerPopNumber(s, &v[k]) }; c.ctm = CGAffineTransform(a: v[0], b: v[1], c: v[2], d: v[3], tx: v[4], ty: v[5]).concatenating(c.ctm) }
    CGPDFOperatorTableSetCallback(t, "BT") { _, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); c.tm = .identity; c.tlm = .identity }
    CGPDFOperatorTableSetCallback(t, "Tm") { s, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); var v = [CGPDFReal](repeating: 0, count: 6); for k in (0..<6).reversed() { CGPDFScannerPopNumber(s, &v[k]) }; c.tm = CGAffineTransform(a: v[0], b: v[1], c: v[2], d: v[3], tx: v[4], ty: v[5]); c.tlm = c.tm }
    CGPDFOperatorTableSetCallback(t, "Td") { s, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); var y: CGPDFReal = 0, x: CGPDFReal = 0; CGPDFScannerPopNumber(s, &y); CGPDFScannerPopNumber(s, &x); c.tlm = CGAffineTransform(translationX: x, y: y).concatenating(c.tlm); c.tm = c.tlm }
    CGPDFOperatorTableSetCallback(t, "Tf") { s, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); var z: CGPDFReal = 0; CGPDFScannerPopNumber(s, &z); c.size = z }
    func show(_ c: Scan, _ n: Int) { let m = c.tm.concatenating(c.ctm); c.out.append((m.tx, m.ty, n, c.size * hypot(m.a, m.b))) }
    CGPDFOperatorTableSetCallback(t, "Tj") { s, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); var p: CGPDFStringRef?; CGPDFScannerPopString(s, &p); let m = c.tm.concatenating(c.ctm); c.out.append((m.tx, m.ty, p.map(CGPDFStringGetLength) ?? 0, c.size * hypot(m.a, m.b))) }
    CGPDFOperatorTableSetCallback(t, "TJ") { s, i in let c = Unmanaged<Scan>.fromOpaque(i!).takeUnretainedValue(); var a: CGPDFArrayRef?; CGPDFScannerPopArray(s, &a); var n = 0; if let a { for k in 0..<CGPDFArrayGetCount(a) { var p: CGPDFStringRef?; if CGPDFArrayGetString(a, k, &p), let p { n += CGPDFStringGetLength(p) } } }; let m = c.tm.concatenating(c.ctm); c.out.append((m.tx, m.ty, n, c.size * hypot(m.a, m.b))) }
    let scanner = CGPDFScannerCreate(CGPDFContentStreamCreateWithPage(page), t, Unmanaged.passUnretained(c).toOpaque())
    CGPDFScannerScan(scanner)
    return c.out.map { ($0.x, height - $0.y, $0.n, $0.s) }
}

/// What the Mac makes of an object's words: `lines` by NSLayoutManager, which `TextLayout.lines` uses, `drawn` as the renderer puts them down: x, baseline and number of glyphs of every piece, from the corner of the text.
func layout(_ e: ProElement) -> [String: Any] {
    let l = TextLayout(e), storage = NSTextStorage(attributedString: l.text), m = NSLayoutManager(), box = NSTextContainer(size: CGSize(width: l.area.width, height: 1e6))
    box.lineFragmentPadding = 0; m.usesFontLeading = true; m.addTextContainer(box); storage.addLayoutManager(m)
    var lines: [[Any]] = []
    m.enumerateLineFragments(forGlyphRange: m.glyphRange(for: box)) { r, used, _, g, _ in let c = m.characterRange(forGlyphRange: g, actualGlyphRange: nil); lines.append([c.location, c.length] + [used.minX, used.minY, used.width, used.height].map(number)) }
    func r(_ f: CGRect) -> [Any] { [f.minX, f.minY, f.width, f.height].map(number) }
    // Letters another font lends, and which one: not every computer has the same ones.
    var lent: [String: String] = [:]
    l.text.enumerateAttribute(.font, in: l.text.fullRange) { v, r, _ in
        guard let f = v as? NSFont else { return }
        for c in (l.text.string as NSString).substring(with: r) where !c.isWhitespace { let s = String(c), name = CTFontCopyPostScriptName(CTFontCreateForString(f, s as CFString, CFRange(location: 0, length: s.utf16.count))) as String; if name != f.fontName { lent[s] = name } }
    }
    return ["lent": lent, "raw": e.raw.encoded().base64EncodedString(), "text": l.text.string, "scale": number(l.scale * 1000), "height": number(l.height), "top": number(l.top), "frame": r(l.frame), "area": r(l.area), "lines": lines,
            "drawn": drawn(l.text, l.area.width, max(4000, l.height + 100)).filter { $0.n > 0 }.map { [number($0.x), number($0.y), $0.n] as [Any] }]
}

let arguments = Array(CommandLine.arguments.dropFirst()), files = arguments.dropFirst()
switch arguments.first {
case "read": for f in files { try! json(dump(RichText.parse(bytes(f)))).write(toFile: f.replacingOccurrences(of: ".rtf", with: ".json"), atomically: true, encoding: .utf8) }
case "check": for f in files { print(json(dump(RichText.parse(bytes(f))))) }
case "samples":
    let folder = files.first!
    let base: [NSAttributedString.Key: Any] = RichText.attributes(font: "HelveticaNeue", size: 80, color: .white)
    func save(_ name: String, _ s: NSAttributedString) { try! s.rtfData!.write(to: URL(fileURLWithPath: folder).appendingPathComponent(name + ".rtf")) }
    save("mac-signs", NSAttributedString(string: "Hello {x} \\ wörld — “q” привет Բարեւ 😀\nsecond\u{2028}line\ttab\u{a0}nbsp\nend", attributes: base))
    let m = NSMutableAttributedString()
    func add(_ s: String, _ d: [NSAttributedString.Key: Any]) { m.append(NSAttributedString(string: s, attributes: base.merging(d) { $1 })) }
    add("a", [.kern: 2.5]); add("b", [.kern: -1.0]); add("c", [.baselineOffset: 5.0]); add("d", [.baselineOffset: -5.5]); add("e", [.superscript: 1]); add("f", [.superscript: -1]); add("g", [.superscript: 2])
    add("h", [.strokeWidth: -3.0, .strokeColor: NSColor(srgbRed: 1, green: 0, blue: 0, alpha: 1)]); add("i", [.strokeWidth: 4.5]); add("j", [.backgroundColor: NSColor(srgbRed: 0.2, green: 0.4, blue: 0.6, alpha: 0.5)])
    add("k", [.underlineStyle: 1, .underlineColor: NSColor(srgbRed: 0, green: 1, blue: 0, alpha: 1)]); add("l", [.underlineStyle: 2]); add("m", [.underlineStyle: 9]); for p in 1...4 { add("n\(p)", [.underlineStyle: 1 | p << 8]); add("t\(p)", [.underlineStyle: 2 | p << 8]) }
    add("o", [.underlineStyle: 1 | 0x8000]); add("p", [.strikethroughStyle: 1]); add("q", [.strikethroughStyle: 9, .strikethroughColor: NSColor(srgbRed: 0, green: 0, blue: 1, alpha: 1)]); add("r", [.strikethroughStyle: 2 | 0x100])
    add("s", [.foregroundColor: NSColor(srgbRed: 0.123456, green: 0.4, blue: 0.6, alpha: 0.25)]); add("t", [.foregroundColor: NSColor(white: 0.5, alpha: 1)]); add("u", [.ligature: 0])
    add("v", [.font: NSFont(name: "HelveticaNeue-BoldItalic", size: 42.25)!]); add("w", [.font: NSFont(name: "HelveticaNeue-Bold", size: 42.5)!]); add("x", [.font: NSFont(name: "TimesNewRomanPS-ItalicMT", size: 42.5)!])
    save("mac-letters", m)
    let q = NSMutableAttributedString()
    func paragraph(_ s: String, _ f: (NSMutableParagraphStyle) -> Void) { let p = NSMutableParagraphStyle(); f(p); q.append(NSAttributedString(string: s + "\n", attributes: base.merging([.paragraphStyle: p]) { $1 })) }
    paragraph("left") { $0.alignment = .left }; paragraph("natural") { $0.alignment = .natural }; paragraph("justified") { $0.alignment = .justified }; paragraph("right") { $0.alignment = .right }
    paragraph("indents") { $0.firstLineHeadIndent = 20.5; $0.headIndent = 10; $0.tailIndent = -30 }; paragraph("tail") { $0.tailIndent = 500 }; paragraph("multiple") { $0.lineHeightMultiple = 0.8 }
    paragraph("both") { $0.minimumLineHeight = 50; $0.maximumLineHeight = 60.5 }; paragraph("exact") { $0.minimumLineHeight = 50; $0.maximumLineHeight = 50 }; paragraph("least") { $0.minimumLineHeight = 50 }; paragraph("most") { $0.maximumLineHeight = 50 }
    paragraph("spacing") { $0.lineSpacing = 7; $0.paragraphSpacing = 8.5; $0.paragraphSpacingBefore = 9 }; paragraph("all") { $0.lineHeightMultiple = 1.2; $0.minimumLineHeight = 50; $0.maximumLineHeight = 60; $0.lineSpacing = 7 }
    paragraph("tabs") { $0.tabStops = [NSTextTab(textAlignment: .left, location: 100), NSTextTab(textAlignment: .right, location: 200), NSTextTab(textAlignment: .center, location: 300.5), NSTextTab(type: .decimalTabStopType, location: 400)]; $0.defaultTabInterval = 50 }
    let disc = NSTextList(markerFormat: .disc, options: 0), numbers = NSTextList(markerFormat: .init("{decimal}."), options: 0), roman = NSTextList(markerFormat: .init("({upper-roman})"), options: 0); numbers.startingItemNumber = 3
    for s in ["one", "two"] { paragraph(s) { $0.textLists = [disc]; $0.headIndent = 36 } }
    for s in ["three", "four"] { paragraph(s) { $0.textLists = [numbers] } }
    paragraph("roman") { $0.textLists = [roman] }; paragraph("backwards") { $0.baseWritingDirection = .rightToLeft }
    save("mac-paragraphs", q)
case "styles":
    var cases: [[String: Any]] = []
    func add(_ name: String, _ e: ProElement) {
        var again = ProElement(name: "again", frame: ProRect(0, 0, 100, 100), rtf: nil); again.id = "id"
        RichText.store(RichText.styled(e), in: &again, emptyStyle: RichText.baseAttributes(e))
        let base = RichText.baseAttributes(e)
        cases.append(["name": name, "element": e.raw.encoded().base64EncodedString(), "styled": dump(RichText.styled(e)), "display": dump(RichText.display(e)), "base": dump(NSAttributedString(string: "x", attributes: base)), "stored": again.raw.encoded().base64EncodedString()])
    }
    func text(_ s: String, _ d: [NSAttributedString.Key: Any] = [:]) -> NSMutableAttributedString { NSMutableAttributedString(string: s, attributes: RichText.attributes(font: "Georgia", size: 60, color: .white).merging(d) { $1 }) }
    func object(_ s: NSAttributedString, _ f: (inout ProElement) -> Void = { _ in }) -> ProElement { var e = ProElement(name: "text", frame: ProRect(0, 0, 800, 400), rtf: Data()); RichText.store(s, in: &e, emptyStyle: text("x").attributes(at: 0, effectiveRange: nil)); f(&e); return e }
    func caps(_ s: String, _ c: ProElement.Capitalization) -> NSAttributedString { let m = text(s); m.addAttribute(.proCaps, value: c.rawValue, range: m.fullRange); return m }
    let words = "the lord of the rings, and it’s o'neil well-known ßtraße ǆ élan\nв начале было слово и бог\nև սիրեց աշխարհը"
    for c in ProElement.Capitalization.allCases { add("caps \(c.rawValue)", object(caps(words, c))) }
    let part = text("one Two three four"); part.addAttribute(.proCaps, value: 1, range: NSRange(location: 4, length: 3)); part.addAttribute(.proCaps, value: 2, range: NSRange(location: 8, length: 5)); part.addAttribute(.foregroundColor, value: NSColor(srgbRed: 1, green: 0, blue: 0, alpha: 1), range: NSRange(location: 5, length: 5)); add("caps of parts", object(part))
    for t in ProElement.LineTransform.allCases { add("lines \(t.rawValue)", object(text("One two\nthree\u{2028}\nfour  é😀x")) { $0.lineTransform = t }) }
    var gradient = ProGradient(); gradient.angle = 30; gradient.stops = [.init(ProColor(1, 0, 0), 0), .init(ProColor(0, 0, 1), 0.5), .init(ProColor(0, 1, 0), 1)]
    let filled = text("gradient across cut media other"); filled.addAttribute(.proFill, value: ProTextFill.gradient(gradient, acrossSlide: false), range: NSRange(location: 0, length: 8)); filled.addAttribute(.proFill, value: ProTextFill.gradient(gradient, acrossSlide: true), range: NSRange(location: 9, length: 6)); filled.addAttribute(.proFill, value: ProTextFill.cutOut, range: NSRange(location: 16, length: 3)); filled.addAttribute(.proFill, value: ProTextFill.media(Data([10, 1, 65])), range: NSRange(location: 20, length: 5)); filled.addAttribute(.proFill, value: ProTextFill.other(Data([8, 1])), range: NSRange(location: 26, length: 5)); add("fills", object(filled))
    for (n, f) in [ProTextFill.gradient(gradient, acrossSlide: true), .cutOut, .media(Data([10, 1, 65])), .other(Data([8, 1]))].enumerated() { let m = text("whole"); m.addAttribute(.proFill, value: f, range: m.fullRange); add("fill \(n)", object(m)); add("fill of the object \(n)", object(m) { e in e.raw.edit([1, 13, 3]) { $0.set(13, messages: []) } }) }
    let custom = text("custom"); custom.addAttribute(.proCustom(6), value: Data([0x30, 5]), range: NSRange(location: 1, length: 3)); add("custom", object(custom))
    let rich = text("Styles", [.kern: 3.5, .underlineStyle: 9 | 0x8000, .strikethroughStyle: 2 | 0x200, .underlineColor: NSColor(srgbRed: 1, green: 0, blue: 0, alpha: 1), .strikethroughColor: NSColor(srgbRed: 0, green: 1, blue: 0, alpha: 1), .strokeWidth: -4, .strokeColor: NSColor(srgbRed: 0, green: 0, blue: 1, alpha: 0.5), .backgroundColor: NSColor(srgbRed: 0, green: 0, blue: 0, alpha: 0.5), .superscript: 1, .font: NSFont(name: "Georgia-BoldItalic", size: 44)!])
    add("letters", object(rich))
    func paragraph(_ m: NSMutableAttributedString, _ f: (NSMutableParagraphStyle) -> Void) -> NSMutableAttributedString { let p = NSMutableParagraphStyle(); p.alignment = .left; f(p); m.addAttribute(.paragraphStyle, value: p, range: m.fullRange); return m }
    add("paragraph", object(paragraph(text("a\nb")) { $0.alignment = .justified; $0.firstLineHeadIndent = 10; $0.headIndent = 20; $0.tailIndent = 300; $0.lineHeightMultiple = 0.9; $0.maximumLineHeight = 90; $0.minimumLineHeight = 30; $0.lineSpacing = 4; $0.paragraphSpacing = 5; $0.paragraphSpacingBefore = 6 }))
    for (f, _) in RichText.listFormats { let l = NSTextList(markerFormat: .init("(" + f.rawValue + ")."), options: 0); l.startingItemNumber = 3; add("list \(f.rawValue)", object(paragraph(text("one\ntwo\n\nthree")) { $0.textLists = [l] })) }
    let l = NSTextList(markerFormat: .init("{decimal}."), options: 0), mixed = paragraph(text("one\ntwo\n")) { $0.textLists = [l] }; mixed.append(paragraph(text("plain\n")) { _ in }); mixed.append(paragraph(text("one again")) { $0.textLists = [l] }); add("list twice", object(mixed))
    add("empty", object(NSAttributedString())); add("empty with everything", object(NSAttributedString()) { e in var o = ProElement(name: "", frame: ProRect(0, 0, 1, 1)); RichText.store(rich, in: &o); e.raw.edit([1, 13, 3]) { $0 = o.raw.at(1, 13, 3)!; $0.set(13, messages: []) } })
    var bare = ProElement(name: "bare", frame: ProRect(0, 0, 10, 10)); bare.raw.edit([1, 13]) { $0.set(9, int: 1) }; add("bare", bare)
    let missing = text("missing"); missing.addAttribute(.proMissingFont, value: "Nobody-BoldItalic", range: missing.fullRange); add("missing font", object(missing))
    try! lines(cases).write(toFile: files.first!, atomically: true, encoding: .utf8)
case "layouts":
    var cases: [[String: Any]] = []
    CTFontManagerRegisterFontsForURL(URL(fileURLWithPath: files.last!) as CFURL, .process, nil)
    func text(_ s: String, _ font: String = "ArialMT", _ size: Double = 80, _ al: ProElement.Alignment = .center, _ d: [NSAttributedString.Key: Any] = [:]) -> NSMutableAttributedString { NSMutableAttributedString(string: s, attributes: RichText.attributes(font: font, size: size, color: .white, alignment: al).merging(d) { $1 }) }
    func add(_ name: String, _ s: NSAttributedString, _ w: Double = 900, _ height: Double = 600, _ change: (inout ProElement) -> Void = { _ in }) {
        var e = ProElement(name: name, frame: ProRect(100, 50, w, height), rtf: Data()); RichText.store(s, in: &e); e.id = "00000000-0000-4000-8000-000000000000"; change(&e)
        var o = layout(e); o["name"] = name; cases.append(o)
    }
    func para(_ m: NSMutableAttributedString, _ f: (NSMutableParagraphStyle) -> Void) -> NSMutableAttributedString { let p = NSMutableParagraphStyle(); p.alignment = .left; f(p); m.addAttribute(.paragraphStyle, value: p, range: m.fullRange); return m }
    let latin = "The quick brown fox jumps over the lazy dog, and keeps running AVATAR To Wa. (Yes!)", russian = "Съешь же ещё этих мягких французских булок, да выпей чаю", armenian = "Բարի լույս, ինչպես ես այսօր եղբայր, գնանք միասին տուն"
    let fonts = ["ArialMT", "Georgia", "Georgia-BoldItalic", "TimesNewRomanPSMT", "Verdana", "CourierNewPSMT", "TrebuchetMS", "Impact", "ComicSansMS", "HelveticaNeue", "Helvetica", "Helvetica-Bold", "Times-Roman", "Courier", "AvenirNext-DemiBold", "Futura-Medium", "GillSans", "UnboundedVariable-Regular", "UnboundedVariable-Bold"]
    for f in fonts { for (n, w) in [(80.0, 900.0), (33.3, 420)] { add("latin \(f) \(n)", text(latin, f, n), w) } }
    for f in ["ArialMT", "Georgia", "TimesNewRomanPSMT", "Verdana", "UnboundedVariable-Regular"] { add("russian \(f)", text(russian, f), 900) }
    for (n, w) in [(12.0, 200.0), (300, 1800), (7.5, 90), (61.7, 700)] { add("size \(n)", text(latin, "ArialMT", n), w) }
    for f in ["ArialMT", "Georgia"] { add("armenian \(f)", text(armenian, f)); add("languages \(f)", text("Hello привет բարեւ 你好 こんにちは 안녕 שלום →✓ 😀 end", f)) }
    for (n, t) in [("armenian", armenian), ("armenian again", "Ամեն ինչ սկսվում է փոքրից, և մեծանում է օրեցօր. ո՞վ գիտի"), ("greek", "Καλημέρα σε όλους, ο ήλιος ανατέλλει ξανά"), ("chinese", "春天来了，花园里开满了美丽的花朵。孩子们在草地上奔跑（真的）。"), ("japanese", "ゆっくりとコーヒーを飲みながら、「日曜日」の新聞を読みます。"), ("korean", "오늘은 날씨가 아주 좋아서 산책을 갑니다."), ("hebrew", "בוקר טוב לכולם, היום יום יפה מאוד (באמת)")] { for w in [440.0, 640] { add("\(n) in one font \(w)", text(t, "ArialUnicodeMS", 60, .left), w) } }
    for w in [200.0, 330, 480, 1200] { add("width \(w)", text(latin, "Georgia", 60), w) }
    for al in ProElement.Alignment.allCases { add("alignment \(al.rawValue)", text("  Spaces  at both   ends and  \nin the   middle \n\nand an empty line\n", "ArialMT", 70, al), 700) }
    add("long word", text("Donaudampfschifffahrtsgesellschaftskapitaen", "ArialMT", 90), 500); add("long word after others", text("The Donaudampfschifffahrtsgesellschaftskapitaen sings", "ArialMT", 90), 500); add("narrower than a letter", text("Wide", "ArialMT", 90), 30)
    add("where lines may break", text("well-known half—dash two–three and/or a.b.c (some) [others] “quotes” one,two e-mail@home.net 1,234.56 50% $30 no\u{a0}break\u{a0}here soft\u{ad}hyphen", "ArialMT", 60, .left), 260)
    for w in [180.0, 260, 340, 420] { add("breaks at \(w)", text("«Привет», — сказал он; well-known—dash, half–way and/or http://a.b/c?d=e&f=g 12/25/2026 A/B x=y+z i.e. (note) end… ok!? #tag @me 5°C 3×4 №5", "ArialMT", 50, .left), w) }
    add("line separator", text("one\u{2028}two three\u{2028}\u{2028}four\nfive\u{2028}", "ArialMT", 60), 700)
    add("chinese", text("春天来了，花园里开满了美丽的花朵。孩子们在草地上奔跑（真的）。", "ArialMT", 60, .left), 440); add("japanese", text("ゆっくりとコーヒーを飲みながら、「日曜日」の新聞を読みます。", "ArialMT", 60, .left), 440)
    let P: [(String, (NSMutableParagraphStyle) -> Void)] = [("multiple 0.8", { $0.lineHeightMultiple = 0.8 }), ("multiple 1.5", { $0.lineHeightMultiple = 1.5 }), ("least", { $0.minimumLineHeight = 130 }), ("most", { $0.maximumLineHeight = 60 }), ("exact", { $0.minimumLineHeight = 70; $0.maximumLineHeight = 70 }), ("spacing", { $0.lineSpacing = 15 }), ("spacing -10", { $0.lineSpacing = -10 }), ("spacing -1", { $0.lineSpacing = -1 }), ("paragraphs", { $0.paragraphSpacing = 25; $0.paragraphSpacingBefore = 10 }), ("everything", { $0.lineHeightMultiple = 0.9; $0.lineSpacing = 5; $0.paragraphSpacing = 25; $0.paragraphSpacingBefore = 10 }),
        ("indents", { $0.firstLineHeadIndent = 60; $0.headIndent = 20; $0.tailIndent = -40 }), ("tail 400", { $0.tailIndent = 400; $0.alignment = .right }), ("centred indents", { $0.firstLineHeadIndent = 100; $0.alignment = .center }), ("right", { $0.headIndent = 50; $0.alignment = .right })]
    for (n, f) in P { let m = para(text("Several words that take two lines\nand another paragraph of them", "ArialMT", 60, .left), f); m.addAttribute(.font, value: NSFont(name: "Georgia", size: 90)!, range: NSRange(location: 8, length: 5)); add("paragraph " + n, para(text("Several words that take two lines\nand another paragraph of them", "ArialMT", 60, .left), f), 600); add("mixed " + n, m, 600) }
    add("tabs", para(text("a\tb\tc\td\te\tf\tg", "ArialMT", 40, .left)) { _ in }, 900); add("tabs that wrap", para(text("some\twords\twith\ttabs\tbetween", "ArialMT", 60, .left)) { _ in }, 400)
    add("tab stops", para(text("a\tright\tmiddle\t12.5\tz\tend\tend", "ArialMT", 40, .left)) { $0.tabStops = [NSTextTab(textAlignment: .right, location: 200), NSTextTab(textAlignment: .center, location: 400), NSTextTab(type: .decimalTabStopType, location: 600), NSTextTab(textAlignment: .left, location: 700)] }, 900)
    add("tab interval", para(text("a\tb\tc\td", "ArialMT", 40, .left)) { $0.tabStops = []; $0.defaultTabInterval = 150 }, 900); add("tabs centred", para(text("a\tb\tc", "ArialMT", 40, .left)) { $0.alignment = .center }, 900)
    for size in [30.0, 80] { for (n, f) in [("disc", "{disc}"), ("numbers", "{decimal}.")] { let l = NSTextList(markerFormat: .init(f), options: 0); add("list \(n) \(size)", para(text("first of them\nsecond, longer than the first one, on two lines\nthird", "ArialMT", size, .left)) { $0.textLists = [l] }, 900); add("list indented \(n) \(size)", para(text("first of them\nsecond, longer than the first one, on two lines\nthird", "ArialMT", size, .left)) { $0.textLists = [l]; $0.headIndent = 100; $0.alignment = n == "disc" ? .center : .left }, 900) } }
    for k in [5.0, -4, 0.5] { add("kerned \(k)", text("AVATAR office affluent fi", "Georgia", 80, .center, [.kern: k]), 500); add("kerned right \(k)", text("AVATAR office affluent fi", "ArialMT", 80, .right, [.kern: k]), 500) }
    let colours = text("AVATAR office", "ArialMT", 100); for (i, c) in [NSColor.red, .green, .blue, .white, .red, .green].enumerated() { colours.addAttribute(.foregroundColor, value: c.usingColorSpace(.sRGB)!, range: NSRange(location: i, length: 1)) }; colours.addAttribute(.foregroundColor, value: NSColor(srgbRed: 1, green: 0, blue: 0, alpha: 1), range: NSRange(location: 9, length: 1)); add("letters of other colours", colours)
    let sizes = text("big small Big", "ArialMT", 100, .left); sizes.addAttribute(.font, value: NSFont(name: "ArialMT", size: 30)!, range: NSRange(location: 4, length: 5)); sizes.append(text("\nsmall again and some more words", "ArialMT", 30, .left)); add("sizes", sizes, 400)
    for (n, d) in [("up", [.baselineOffset: 20.0]), ("down", [.baselineOffset: -20.0]), ("super", [.superscript: 1]), ("sub", [.superscript: -1]), ("super 2", [.superscript: 2]), ("expansion", [.expansion: 0.3]), ("no ligatures", [.ligature: 0])] as [(String, [NSAttributedString.Key: Any])] { for f in ["ArialMT", "Georgia"] { let m = text("office H", f, 90, .left); m.append(text("2fi", f, 60, .left, d)); m.append(text("O\nnext", f, 90, .left)); add("\(n) \(f)", m) } }
    // Boxes
    let lyric = "Several words of a song\nthat stand in a box\nof some size"
    for m in ProElement.Scaling.allCases { for v in ProElement.VerticalAlignment.allCases { add("box \(m.rawValue) \(v.rawValue)", text(lyric, "Georgia", 100), 1000, 260) { $0.textScaling = m; $0.verticalAlignment = v; $0.margins = ProInsets(left: 10, right: 30, top: 20, bottom: 5) } } ; add("small in a big box \(m.rawValue)", text("Hi there", "Georgia", 20), 700, 500) { $0.textScaling = m } }
    add("no smaller than", text(lyric, "Georgia", 100), 1000, 200) { $0.textScaling = .fontDown; $0.smallestText = 60 }; add("one long word that shrinks", text("Donaudampfschifffahrtsgesellschaft and", "ArialMT", 90), 500, 900) { $0.textScaling = .fontDown }
    add("ticker", text("Words that run along the edge of the screen and never end", "ArialMT", 80, .left), 600, 120) { var s = ProScroller(); s.isEnabled = true; $0.scroller = s }
    add("backwards", text("שלום עולם abc 123 טוב", "ArialMT", 80, .natural), 500); add("backwards in the middle", text("Peace שלום עולם of all", "ArialMT", 80, .left), 500)
    try! lines(cases).write(toFile: files.first!, atomically: true, encoding: .utf8)
case "pictures":
    // Slides of 960 × 540, drawn half as big. `picture.png` is the picture in them; its corners have different colours.
    CTFontManagerRegisterFontsForURL(URL(fileURLWithPath: files.last!) as CFURL, .process, nil)
    let folder = URL(fileURLWithPath: files.first!), space = CGColorSpace(name: CGColorSpace.sRGB)!
    func save(_ i: CGImage, _ name: String) { try! NSBitmapImageRep(cgImage: i).representation(using: .png, properties: [:])!.write(to: folder.appendingPathComponent(name + ".png")) }
    let art = CGContext(data: nil, width: 288, height: 192, bitsPerComponent: 8, bytesPerRow: 0, space: space, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    art.scaleBy(x: 3, y: 3)
    for (x, y, r, g, b) in [(0, 32, 0.9, 0.2, 0.2), (48, 32, 0.2, 0.8, 0.3), (0, 0, 0.2, 0.3, 0.9), (48, 0, 0.95, 0.85, 0.2)] { art.setFillColor(red: r, green: g, blue: b, alpha: 1); art.fill(CGRect(x: x, y: y, width: 48, height: 32)) }
    art.setFillColor(gray: 1, alpha: 1); art.fillEllipse(in: CGRect(x: 32, y: 16, width: 32, height: 32)); art.setFillColor(gray: 0, alpha: 1); art.fill(CGRect(x: 40, y: 34, width: 8, height: 8))
    save(art.makeImage()!, "picture")
    let picture = NSBitmapImageRep(data: try! Data(contentsOf: folder.appendingPathComponent("picture.png")))!.cgImage!
    var list: [[String: Any]] = []
    func sheet(_ name: String, _ color: ProColor, _ e: [ProElement]) {
        var s = ProSlide(size: ProSize(960, 540)); s.drawsBackground = true; s.background = color; s.id = "00000000-0000-4000-8000-000000000000"; s.elements = e
        var r = SlideRenderer(); r.image = { _ in picture }
        save(r.image(s, pixels: CGSize(width: 480, height: 270))!, name); list.append(["name": name, "slide": s.raw.encoded().base64EncodedString()])
    }
    var count = 0
    /// The n-th place of a sheet with so many across and down.
    func place(_ n: Int, _ across: Int, _ down: Int, _ gap: Double = 24) -> ProRect { let w = 960 / Double(across), h = 540 / Double(down); return ProRect(Double(n % across) * w + gap, Double(n / across) * h + gap, w - gap * 2, h - gap * 2) }
    func object(_ f: ProRect, _ change: (inout ProElement) -> Void) -> ProElement { var e = ProElement(name: "o", frame: f); count += 1; e.id = String(format: "%08d-0000-4000-8000-000000000000", count); e.setShape(.rectangle); e.fillEnabled = true; e.fillColor = ProColor(0.9, 0.55, 0.2); change(&e); return e }
    func text(_ s: String, _ size: Double, _ f: ProRect, _ font: String = "Arial-BoldMT", _ d: [NSAttributedString.Key: Any] = [:], _ change: (inout ProElement) -> Void = { _ in }) -> ProElement {
        var e = ProElement(name: "t", frame: f, rtf: Data()); count += 1; e.id = String(format: "%08d-0000-4000-8000-000000000000", count); e.setShape(.rectangle)
        RichText.store(NSAttributedString(string: s, attributes: RichText.attributes(font: font, size: size, color: .white, alignment: .center).merging(d) { $1 }), in: &e); change(&e); return e
    }
    func media(_ f: (inout ProMedia) -> Void) -> ProMedia { var m = ProMedia(url: URL(fileURLWithPath: "/picture.png"), content: .image, size: .init(96, 64)); m.raw.edit([1]) { $0.set(1, string: "00000000-0000-4000-8000-000000000000") }; f(&m); return m }
    let dark = ProColor(0.1, 0.12, 0.2), light = ProColor(0.85, 0.87, 0.9), red = ProColor(0.9, 0.1, 0.1), blue = ProColor(0.1, 0.2, 0.9), green = ProColor(0.1, 0.8, 0.3)
    let shapes: [ProShape] = [.rectangle, .ellipse, .triangle, .rightTriangle, .rhombus, .star(points: 5, inner: 0.4), .polygon(sides: 6), .arrow(x: 0.6, y: 0.25), .doubleArrow(x: 0.75, y: 0.25), .rounded(0.3), .rounded(0.5)]
    sheet("shapes", dark, shapes.enumerated().map { n, s in object(place(n, 4, 3)) { $0.setShape(s) } } + [object(place(11, 4, 3)) { $0.setPath([ProPathPoint(x: 0, y: 1, inX: 0, inY: 1, outX: 0.1, outY: 0), ProPathPoint(x: 0.5, y: 0.5, inX: 0.4, inY: 1, outX: 0.6, outY: 0), ProPathPoint(x: 1, y: 0, inX: 1, inY: 1, outX: 1, outY: 0)], closed: false); $0.fillEnabled = false; $0.strokeEnabled = true; $0.strokeWidth = 8; $0.strokeColor = .white }])
    sheet("outlines", dark, shapes.enumerated().map { n, s in object(place(n, 4, 3)) { $0.setShape(s); $0.fillEnabled = n % 2 == 0; $0.strokeEnabled = true; $0.strokeWidth = [2, 6, 12][n % 3]; $0.strokeColor = ProColor(1, 1, 1, n % 4 == 0 ? 0.5 : 1); $0.strokeStyle = n % 4 } })
    func gradient(_ kind: ProGradient.Kind, _ angle: Double, _ length: Double = 1, _ stops: [ProGradient.Stop] = [.init(red, 0), .init(blue, 1)]) -> ProGradient { ProGradient(kind: kind, angle: angle, length: length, stops: stops) }
    func stop(_ c: ProColor, _ p: Double, _ b: Double = 0.5) -> ProGradient.Stop { var s = ProGradient.Stop(c, p); s.blend = b; return s }
    let clear = ProColor(1, 1, 0, 0), three = [stop(red, 0), stop(green, 0.5), stop(blue, 1)]
    let gradients = [gradient(.linear, 0), gradient(.linear, 45), gradient(.linear, 90), gradient(.linear, 200), gradient(.linear, 270, 0.5), gradient(.linear, 0, 2), gradient(.linear, 0, 1, three), gradient(.linear, 0, 1, [stop(red, 0, 0.2), stop(blue, 1)]),
        gradient(.linear, 0, 1, [stop(red, 0.5), stop(blue, 0.5)]), gradient(.linear, 0, 1, [stop(red, 0), stop(clear, 1)]), gradient(.radial, 0), gradient(.radial, 0, 0.5, three), gradient(.radial, 0, 1, [stop(red, 0.2, 0.8), stop(blue, 0.7)]), gradient(.angle, 0), gradient(.angle, 90, 1, three), gradient(.angle, 200, 1, three)]
    sheet("gradients", light, gradients.enumerated().map { n, g in object(place(n, 4, 4, 10)) { $0.setShape(n % 5 == 4 ? .ellipse : .rectangle); $0.fillGradient = g } })
    let shadows = [ProShadow(angle: 315, offset: 20, blur: 0, opacity: 1), ProShadow(angle: 0, offset: 20, blur: 10, opacity: 0.8), ProShadow(angle: 90, offset: 15, blur: 20, opacity: 0.8), ProShadow(angle: 180, offset: 15, blur: 40, opacity: 1), ProShadow(angle: 45, offset: 0, blur: 30, opacity: 1, color: red), ProShadow(angle: 225, offset: 30, blur: 4, opacity: 0.6, color: blue), ProShadow(angle: 270, offset: 10, blur: 80, opacity: 1), ProShadow(angle: 315, offset: 10, blur: 10, opacity: 1), ProShadow(angle: 315, offset: 12, blur: 12, opacity: 1)]
    sheet("shadows", light, shadows.enumerated().map { n, s in object(place(n, 3, 3, 40)) { $0.setShape(n % 2 == 1 ? .ellipse : .rounded(0.2)); $0.shadowEnabled = true; $0.shadow = s; if n == 7 { $0.fillColor = ProColor(1, 1, 1, 0.4); $0.strokeEnabled = true; $0.strokeWidth = 6; $0.strokeColor = blue }; if n == 8 { $0.rotation = 30; $0.opacity = 0.6 } } })
    let styles: [ProFeather.Style] = [.inside, .center, .outside]
    sheet("feathers", dark, (0..<12).map { n in object(place(n, 4, 3, 36)) { $0.setShape(n % 4 == 1 ? .ellipse : n % 4 == 3 ? .star(points: 5, inner: 0.5) : .rectangle); $0.feather = ProFeather(isEnabled: true, style: styles[n / 4], radius: [0.1, 0.4, 1, 0.3][n % 4]); if n % 4 == 0 { $0.strokeEnabled = true; $0.strokeWidth = 6; $0.strokeColor = .white }; if n % 4 == 2 { $0.fillGradient = gradient(.linear, 0) } } })
    let P: [(inout ProMedia) -> Void] = [{ $0.scaling = .fit }, { $0.scaling = .fill }, { $0.scaling = .stretch }, { $0.scaling = .fit; $0.alignment = 1 }, { $0.scaling = .fit; $0.alignment = 5 }, { $0.scaling = .fill; $0.alignment = 3 }, { $0.scaling = .fill; $0.turns = 90 }, { $0.scaling = .fit; $0.turns = 270 }, { $0.scaling = .stretch; $0.turns = 180 }, { $0.scaling = .stretch; $0.flippedHorizontally = true }, { $0.scaling = .fit; $0.flippedVertically = true; $0.turns = 90 },
        { $0.scaling = .stretch; $0.crop = ProInsets(left: 0.25, right: 0.125, top: 0, bottom: 0.25) }, { $0.scaling = .fit; $0.crop = ProInsets(left: 0, right: 0.5, top: 0, bottom: 0) }, { $0.scaling = .fit; $0.blursEdges = true }, { $0.scaling = .fit; $0.blursEdges = true; $0.turns = 90 }, { $0.scaling = .fill }]
    sheet("pictures", dark, P.enumerated().map { n, f in object(place(n, 4, 4, 10)) { $0.fillMedia = media(f); if n == 15 { $0.setShape(.ellipse) }; if n == 12 { $0.rotation = 20 } } })
    let G = gradient(.linear, 270, 1, three), across = gradient(.linear, 0, 1, three)
    func fill(_ f: ProTextFill) -> [NSAttributedString.Key: Any] { [.proFill: f] }
    let behind: (inout ProElement) -> Void = { $0.fillEnabled = true; $0.fillColor = ProColor(0.95, 0.95, 0.9) }
    sheet("words with fills", dark, [text("Gradient", 90, place(0, 2, 3, 10), "Arial-BoldMT", fill(.gradient(G, acrossSlide: false))), text("Across", 90, place(1, 2, 3, 10), "Arial-BoldMT", fill(.gradient(across, acrossSlide: true))), text("Cut out", 90, place(2, 2, 3, 10), "Arial-BoldMT", fill(.cutOut), behind),
        text("Picture", 100, place(3, 2, 3, 10), "Arial-BoldMT", fill(.media(media { $0.scaling = .stretch }.raw.encoded()))), text("Shadow", 90, place(4, 2, 3, 10), "Arial-BoldMT", fill(.gradient(G, acrossSlide: false))) { $0.textShadowEnabled = true; $0.textShadow = ProShadow(angle: 315, offset: 10, blur: 8, opacity: 1, color: red) }, text("Outlined", 90, place(5, 2, 3, 10), "Arial-BoldMT", fill(.gradient(across, acrossSlide: false)).merging([.strokeWidth: -4, .strokeColor: NSColor.white]) { $1 })])
    sheet("words", dark, [text("Outline", 90, place(0, 2, 4, 5), "Arial-BoldMT", [.strokeWidth: 3, .strokeColor: NSColor.white]), text("Both", 90, place(1, 2, 4, 5), "Arial-BoldMT", [.strokeWidth: -5, .strokeColor: NSColor.red]), text("Under line", 70, place(2, 2, 4, 5), "Georgia", [.underlineStyle: 1]), text("Struck out", 70, place(3, 2, 4, 5), "Georgia", [.strikethroughStyle: 1, .strikethroughColor: NSColor.red]),
        text("Behind", 70, place(4, 2, 4, 5), "ArialMT", [.backgroundColor: NSColor.blue]), text("Shadow", 80, place(5, 2, 4, 5), "ArialMT") { $0.textShadowEnabled = true; $0.textShadow = ProShadow(angle: 315, offset: 8, blur: 12, opacity: 1, color: red) }, text("Double", 70, place(6, 2, 4, 5), "ArialMT", [.underlineStyle: 9]), text("Unbounded", 60, place(7, 2, 4, 5), "UnboundedVariable-Bold")])
    func back(_ style: ProLineBackground.Style, _ f: @escaping (inout ProLineBackground) -> Void = { _ in }) -> (inout ProElement) -> Void { { var b = ProLineBackground(); b.isEnabled = true; b.style = style; f(&b); $0.lineBackground = b; $0.fillEnabled = true; $0.fillColor = ProColor(0.8, 0.1, 0.2, 0.7) } }
    sheet("backs of lines", light, [text("Full\nwidth of it", 50, place(0, 3, 2, 10), "ArialMT", [:], back(.fullWidth)), text("As long\n\nas the line is", 40, place(1, 3, 2, 10), "ArialMT", [:], back(.lineWidth)), text("Longest\nline of all", 50, place(2, 3, 2, 10), "ArialMT", [:], back(.longestLine)), text("More\nroom", 50, place(3, 3, 2, 30), "Georgia", [:], back(.lineWidth) { $0.addedWidth = 30; $0.addedHeight = 10; $0.shiftX = 10; $0.shiftY = -5 }),
        text("Less\nroom", 50, place(4, 3, 2, 10), "Georgia", [:], back(.lineWidth) { $0.addedHeight = -20 }), text("With an\nedge", 50, place(5, 3, 2, 10), "Georgia", [:]) { back(.lineWidth)(&$0); $0.strokeEnabled = true; $0.strokeWidth = 4; $0.strokeColor = .white; $0.shadowEnabled = true; $0.shadow = ProShadow(angle: 315, offset: 10, blur: 10, opacity: 1) }])
    sheet("turned", dark, [text("Turned", 60, place(0, 3, 2, 30), "Georgia-Bold", [:]) { behind(&$0); $0.fillColor = blue; $0.rotation = 25 }, text("Mirror", 60, place(1, 3, 2, 30), "Georgia-Bold", [:]) { behind(&$0); $0.fillColor = blue; $0.flippedHorizontally = true }, text("Upside", 60, place(2, 3, 2, 30), "Georgia-Bold", [:]) { behind(&$0); $0.fillColor = blue; $0.flippedVertically = true; $0.rotation = 10 },
        text("Half there", 60, place(3, 3, 2, 30), "Georgia-Bold", [:]) { behind(&$0); $0.fillColor = blue; $0.opacity = 0.5; $0.shadowEnabled = true; $0.shadow = ProShadow(angle: 315, offset: 15, blur: 10, opacity: 1, color: red) }, text("Cut\noff at the\ntop and\nbottom", 70, place(4, 3, 2, 40), "ArialMT", [:]) { behind(&$0); $0.fillColor = blue }, object(place(5, 3, 2, 60)) { $0.fillMedia = media { $0.scaling = .fill }; $0.rotation = 45; $0.shadowEnabled = true; $0.shadow = ProShadow(angle: 0, offset: 20, blur: 10, opacity: 1) }])
    let lyric = "Several made-up words\nthat stand on two lines"
    sheet("a song", dark, [object(ProRect(0, 0, 960, 540)) { $0.fillGradient = gradient(.linear, 270, 1, [stop(ProColor(0.1, 0.3, 0.5), 0), stop(ProColor(0.02, 0.05, 0.1), 1)]) }, text(lyric, 64, ProRect(60, 150, 840, 200), "UnboundedVariable-Bold") { $0.textShadowEnabled = true; $0.textShadow = ProShadow(angle: 315, offset: 4, blur: 10, opacity: 0.8); $0.textScaling = .fontDown }, text("Несколько слов по-русски, маленькими буквами", 28, ProRect(60, 380, 840, 60), "ArialMT")])
    try! lines(list).write(to: folder.appendingPathComponent("slides.json"), atomically: true, encoding: .utf8)
case "themes":
    var cases: [[String: Any]] = []
    func text(_ s: String, _ font: String = "Georgia", _ size: Double = 60, _ color: ProColor = .white, _ d: [NSAttributedString.Key: Any] = [:]) -> NSMutableAttributedString { NSMutableAttributedString(string: s, attributes: RichText.attributes(font: font, size: size, color: color).merging(d) { $1 }) }
    var count = 0
    func box(_ name: String, _ s: NSAttributedString, _ f: ProRect, _ change: (inout ProElement) -> Void = { _ in }) -> ProElement { var e = ProElement(name: name, frame: f, rtf: Data()); RichText.store(s, in: &e, emptyStyle: text("x").attributes(at: 0, effectiveRange: nil)); count += 1; e.id = String(format: "%08d-0000-4000-8000-000000000000", count); change(&e); return e }
    func shape(_ name: String, _ f: ProRect, _ kind: Int = 1) -> ProElement { var e = ProElement(name: name, frame: f); e.raw.set(4, int: kind); count += 1; e.id = String(format: "%08d-0000-4000-8000-000000000000", count); e.fillEnabled = true; return e }
    func slide(_ size: ProSize, _ e: [ProElement]) -> ProSlide { var s = ProSlide(size: size); s.elements = e; s.id = "00000000-0000-4000-8000-000000000000"; return s }
    func out(_ s: ProSlide) -> [String: Any] { ["size": [s.size.width, s.size.height], "order": s.buildOrder, "elements": s.elements.map { ["raw": $0.raw.encoded().base64EncodedString(), "text": dump(RichText.styled($0))] as [String: Any] }] }
    func add(_ name: String, _ theme: ProSlide, _ s: ProSlide) { cases.append(["name": name, "theme": theme.raw.encoded().base64EncodedString(), "slide": s.raw.encoded().base64EncodedString(), "apply": out(Theming.apply(theme, to: s)), "fit": out(Theming.fit(theme, to: s)), "scripture": out(Theming.scripture(theme, to: s))]) }
    let hd = ProSize(1920, 1080), small = ProSize(1024, 768)
    let first = box("Armenian", text("Sample", "Georgia", 108, .white, [.proCaps: 1]), ProRect(100, 100, 1700, 500)) { $0.verticalAlignment = .bottom; $0.shadowEnabled = true; $0.smallestText = 30; $0.textScaling = .fontDown; $0.buildIn = ProBuild(id: "BUILD-A") }
    let second = box("Original", text("Sample", "Arial", 42, ProColor(1, 1, 0)), ProRect(0, 1190, 1920, 300)) { $0.textScaling = .fontUp }
    let back = shape("Back", ProRect(0, 0, 1920, 1080)); var both = slide(hd, [second, back, first]); both.buildOrder = ["BUILD-A"]
    let partly = text("one two three four", "Arial", 80); partly.addAttribute(.foregroundColor, value: NSColor(srgbRed: 1, green: 0, blue: 0, alpha: 1), range: NSRange(location: 4, length: 3)); partly.addAttribute(.font, value: NSFont(name: "Arial-BoldMT", size: 80)!, range: NSRange(location: 8, length: 5)); partly.addAttribute(.underlineStyle, value: 1, range: NSRange(location: 14, length: 4))
    add("names in any order", both, slide(small, [box("original", text("a a a"), ProRect(0, 0, 500, 200)), box("ARMENIAN", partly, ProRect(0, 200, 500, 200))]))
    add("without names", both, slide(small, [box("", text("first words"), ProRect(0, 0, 500, 200)), box("Foo", text("second words that are longer than the others"), ProRect(0, 200, 500, 200))]))
    add("one too many", both, slide(small, [box("Armenian", text("a"), ProRect(0, 0, 500, 200)), box("Original", text("b"), ProRect(0, 200, 500, 200)), box("Third", text("c", "Arial", 33), ProRect(512, 384, 100, 100)), shape("Old", ProRect(1, 1, 1, 1)), shape("Picture", ProRect(10, 10, 100, 100), 2)]))
    add("side by side", both, slide(small, [box("A", text("some words"), ProRect(0, 0, 500, 200)), box("B", text("others"), ProRect(512, 0, 500, 200)) { $0.buildOut = ProBuild(id: "BUILD-B") }]))
    let verse = box(Theming.verse, text("Verse", "Georgia-Bold", 90), ProRect(100, 100, 1700, 700)) { $0.textScaling = .fontDown; $0.smallestText = 50; $0.margins = ProInsets(left: 20, right: 40, top: 10, bottom: 30) }, reference = box(Theming.reference, text("Reference", "Arial", 40, ProColor(0.5, 0.5, 0.5)), ProRect(100, 850, 1700, 150))
    var bible = slide(hd, [back, verse, reference]); bible.background = ProColor(0, 0, 0.5); bible.drawsBackground = true
    add("verse", bible, slide(hd, [box(Theming.reference, text("John 1:1"), ProRect(0, 0, 100, 100)), box("English", text("In the beginning"), ProRect(0, 0, 900, 500)), box("Russian", text("В начале было"), ProRect(960, 0, 900, 500))]))
    add("verse in three", bible, slide(hd, [box("English", text("In the beginning"), ProRect(0, 0, 900, 500)), box("Russian", text("В"), ProRect(960, 0, 900, 500)), box("Third", text(""), ProRect(960, 0, 900, 500))]))
    let long = String(repeating: "All the words of a long verse. ", count: 14)
    cases.append(["name": "excess", "theme": bible.raw.encoded().base64EncodedString(), "texts": [["short"], [long], [long, "short one"], ["", long]], "excess": [["short"], [long], [long, "short one"], ["", long]].map { Theming.excess(in: bible)!($0) }, "across": [["short"], [long], [long, "short one"], ["", long]].map { Theming.excess(in: bible, across: true)!($0) }])
    // Sizes that fill the box
    for m in ProElement.Scaling.allCases { for even in [true, false] {
        let s = text("size of words", "Georgia", 60); if !even { s.addAttribute(.font, value: NSFont(name: "Georgia", size: 33)!, range: NSRange(location: 0, length: 4)) }
        let e = box("a", s, ProRect(0, 0, 900, 300)) { $0.textScaling = m; if m == .fontDown { $0.smallestText = 20 } }
        func after(_ f: (inout TextFit) -> Void) -> [String: Any] { var x = e; TextFit.edit(&x, f); return ["raw": x.raw.encoded().base64EncodedString(), "text": dump(RichText.styled(x))] }
        let f = TextFit(e); func n(_ v: Double?) -> Any { v.map { $0 as Any } ?? NSNull() }
        cases.append(["name": "size \(m.rawValue) \(even)", "element": e.raw.encoded().base64EncodedString(), "fills": f.fills, "size": f.size, "smallest": n(f.smallest), "largest": n(f.largest), "isEven": f.isEven,
            "after": [after { $0.size = 90; $0.fills = false }, after { $0.fills = true; $0.setLargest(50) }, after { $0.fills = true; $0.setSmallest(70) }, after { $0.fills = true; $0.setLargest(nil); $0.setSmallest(nil) }, after { $0.isEven = true }]])
    } }
    try! lines(cases).write(toFile: files.first!, atomically: true, encoding: .utf8)
default: print("read | check | samples | styles")
}
