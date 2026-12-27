import AppKit
import Core
import ProFormat
import Render

// The Mac app as the measure of the Windows one. Built and run by `tests/Render/mac/run`, only on a Mac that has the Mac app built.
//   read <file.rtf>…         what the Mac app reads in RTF, as JSON beside each file
//   check <file.rtf>…        the same, printed
//   samples <folder>         RTF with every style, written by the Mac itself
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
default: print("read | check | samples | styles")
}
