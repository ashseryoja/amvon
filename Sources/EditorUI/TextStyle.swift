import AppKit
import Core
import ProFormat
import Render

/// Changes to text attributes shared by the inspector, the keyboard and the quick style popover.
@MainActor enum TextStyle {
    typealias Attributes = [NSAttributedString.Key: Any]

    nonisolated static func font(_ a: Attributes) -> NSFont { a[.font] as? NSFont ?? .systemFont(ofSize: 42) }
    /// Name of the family as the file knows it, also when it is not installed here.
    nonisolated static func family(_ a: Attributes) -> String { a[.proMissingFont] as? String ?? font(a).familyName ?? font(a).fontName }
    nonisolated static func setFamily(_ f: String, _ a: inout Attributes) {
        let old = font(a), m = NSFontManager.shared, traits = m.traits(of: old).intersection([.boldFontMask, .italicFontMask])
        let new = m.font(withFamily: f, traits: traits, weight: m.weight(of: old), size: old.pointSize) ?? m.font(withFamily: f, traits: [], weight: 5, size: old.pointSize) ?? m.availableMembers(ofFontFamily: f)?.first.flatMap { ($0.first as? String).flatMap { NSFont(name: $0, size: old.pointSize) } }
        if let new { a[.font] = new; a[.proMissingFont] = nil }
    }
    nonisolated static func setFace(_ name: String, _ a: inout Attributes) { if let f = NSFont(name: name, size: font(a).pointSize) { a[.font] = f; a[.proMissingFont] = nil } }
    nonisolated static func setSize(_ s: Double, _ a: inout Attributes) { let f = font(a); a[.font] = NSFont(descriptor: f.fontDescriptor, size: max(1, s)) ?? f }
    nonisolated static func has(_ t: NSFontTraitMask, _ a: Attributes) -> Bool { NSFontManager.shared.traits(of: font(a)).contains(t) }
    nonisolated static func set(_ t: NSFontTraitMask, _ on: Bool, _ a: inout Attributes) { let m = NSFontManager.shared, f = font(a); a[.font] = on ? m.convert(f, toHaveTrait: t) : m.convert(f, toNotHaveTrait: t) }
    nonisolated static func paragraph(_ a: Attributes) -> NSParagraphStyle { a[.paragraphStyle] as? NSParagraphStyle ?? .default }
    nonisolated static func paragraph(_ a: inout Attributes, _ change: (NSMutableParagraphStyle) -> Void) { let p = paragraph(a).mutableCopy() as! NSMutableParagraphStyle; change(p); a[.paragraphStyle] = p }
    nonisolated static func setList(_ format: NSTextList.MarkerFormat?, start: Int = 1, _ a: inout Attributes) {
        let size = font(a).pointSize
        paragraph(&a) { p in
            guard let format else { p.textLists = []; p.headIndent = 0; p.firstLineHeadIndent = 0; p.tabStops = NSParagraphStyle.default.tabStops; return }
            let l = NSTextList(markerFormat: format, options: 0); l.startingItemNumber = max(1, start); p.textLists = [l]
            // Room for the marker grows with the letters.
            let inner = (size * 0.25).rounded(), outer = (size * 0.9).rounded()
            p.firstLineHeadIndent = 0; p.headIndent = outer; p.tabStops = [NSTextTab(textAlignment: .left, location: inner), NSTextTab(textAlignment: .left, location: outer)]
        }
    }

    static func toggle(_ t: NSFontTraitMask, in e: SlideEditor) {
        let on = !e.textAttributes.allSatisfy { has(t, $0) }
        e.style(t == .boldFontMask ? "Bold" : "Italic") { set(t, on, &$0) }
    }
    static func toggleLine(_ key: NSAttributedString.Key, in e: SlideEditor) {
        let on = !e.textAttributes.allSatisfy { ($0[key] as? Int ?? 0) != 0 }
        e.style(key == .underlineStyle ? "Underline" : "Strikethrough") { $0[key] = on ? NSUnderlineStyle.single.rawValue : nil }
    }
    static func resize(_ k: Double, in e: SlideEditor) { e.style("Text size") { setSize((font($0).pointSize * k).rounded(), &$0) } }
}
extension SlideEditor { func zoomBy(_ k: Double) { zoomRequest.send(currentZoom * k) } }
