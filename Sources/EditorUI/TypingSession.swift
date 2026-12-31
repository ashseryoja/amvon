import AppKit
import Combine
import ProFormat
import Render

extension NSAttributedString.Key {
    /// First-line indent a list paragraph has in the file; while typing the words start where they are drawn.
    static let listIndent = NSAttributedString.Key("AmvonListIndent")
}

/// Words of one object being typed in place. The text view holds them at their stored size; the canvas scales the view.
@MainActor final class TypingSession: NSObject, ObservableObject, NSTextViewDelegate {
    let id: String
    let view: TypingView
    /// Bumped when the selection or the style under it changes, so inspectors follow.
    @Published private(set) var revision = 0
    private weak var editor: SlideEditor?
    private let undo = UndoManager()
    private var saved: NSAttributedString, pause: Timer?
    /// The canvas lays the view out again after every change.
    var onChange: (() -> Void)?
    /// Keys that mean something else where the words are typed, such as Tab. True when the command was used up.
    var onCommand: ((Selector) -> Bool)?

    init(_ editor: SlideEditor, _ e: ProElement, selectAll: Bool) {
        self.editor = editor; id = e.id
        let text = RichText.styled(e); saved = text
        view = TypingView.make()
        super.init()
        view.delegate = self
        view.textStorage?.setAttributedString(Self.prepare(text))
        view.typingAttributes = Self.prepared(text.length > 0 ? text.attributes(at: text.length - 1, effectiveRange: nil) : RichText.baseAttributes(e))
        view.setSelectedRange(selectAll ? NSRange(location: 0, length: text.length) : NSRange(location: text.length, length: 0))
        recolor()
    }
    /// Puts the caret where a click was, `p` in the coordinates of `v`. Beside the words it goes to the nearest place.
    func placeCaret(at p: CGPoint, in v: NSView) { view.setSelectedRange(NSRange(location: view.characterIndexForInsertion(at: view.convert(p, from: v)), length: 0)) }
    var text: NSAttributedString { Self.restore(view.textStorage ?? NSAttributedString()) }

    // MARK: Style
    /// One set of attributes for each run under the selection; the whole text when nothing is selected.
    var attributes: [[NSAttributedString.Key: Any]] {
        guard let s = view.textStorage, s.length > 0 else { return [view.typingAttributes] }
        var out: [[NSAttributedString.Key: Any]] = []
        for r in ranges(false) { s.enumerateAttributes(in: r) { a, _, _ in out.append(Self.restored(a)) } }
        return out.isEmpty ? [Self.restored(view.typingAttributes)] : out
    }
    /// Some of the letters are chosen, not all.
    var isPart: Bool { let n = view.selectedRanges.reduce(0) { $0 + $1.rangeValue.length }; return n > 0 && n < view.textStorage?.length ?? 0 }
    private func ranges(_ paragraphs: Bool) -> [NSRange] {
        guard let s = view.textStorage else { return [] }
        let picked = view.selectedRanges.map(\.rangeValue).filter { $0.length > 0 }
        guard !picked.isEmpty else { return [s.fullRange] }
        return paragraphs ? picked.map { (s.string as NSString).paragraphRange(for: $0) } : picked
    }
    func style(paragraphs: Bool, _ change: (inout [NSAttributedString.Key: Any]) -> Void) {
        guard let s = view.textStorage else { return }
        var typed = Self.restored(view.typingAttributes); change(&typed)
        for r in ranges(paragraphs) where r.length > 0 {
            guard view.shouldChangeText(in: r, replacementString: nil) else { continue }
            s.beginEditing(); Self.change(s, r) { a in a = Self.restored(a); change(&a); a = Self.prepared(a) }; s.endEditing()
            view.didChangeText()
        }
        view.typingAttributes = Self.prepared(typed)
        changed()
    }
    static func change(_ s: NSMutableAttributedString, _ range: NSRange, _ change: (inout [NSAttributedString.Key: Any]) -> Void) {
        var runs: [(NSRange, [NSAttributedString.Key: Any])] = []
        s.enumerateAttributes(in: range) { a, r, _ in var b = a; change(&b); runs.append((r, b)) }
        for (r, a) in runs { s.setAttributes(a, range: r) }
    }

    // MARK: List markers are drawn beside the words, not typed
    private static func prepared(_ a: [NSAttributedString.Key: Any]) -> [NSAttributedString.Key: Any] {
        guard let p = a[.paragraphStyle] as? NSParagraphStyle, !p.textLists.isEmpty, a[.listIndent] == nil, let q = p.mutableCopy() as? NSMutableParagraphStyle else { return a }
        var a = a; a[.listIndent] = p.firstLineHeadIndent; q.firstLineHeadIndent = p.headIndent; a[.paragraphStyle] = q
        return a
    }
    private static func restored(_ a: [NSAttributedString.Key: Any]) -> [NSAttributedString.Key: Any] {
        var a = a
        guard let v = a.removeValue(forKey: .listIndent) as? Double, let q = (a[.paragraphStyle] as? NSParagraphStyle)?.mutableCopy() as? NSMutableParagraphStyle else { return a }
        q.firstLineHeadIndent = v; a[.paragraphStyle] = q
        return a
    }
    static func prepare(_ s: NSAttributedString) -> NSAttributedString { let m = NSMutableAttributedString(attributedString: s); change(m, m.fullRange) { $0 = prepared($0) }; return m }
    static func restore(_ s: NSAttributedString) -> NSAttributedString { let m = NSMutableAttributedString(attributedString: s); change(m, m.fullRange) { $0 = restored($0) }; return m }

    // MARK: Changes
    /// Gradients and cut-outs cannot be typed in, so the words show in a plain colour that can be read.
    private func recolor() {
        guard let s = view.textStorage, let m = view.layoutManager else { return }
        m.removeTemporaryAttribute(.foregroundColor, forCharacterRange: s.fullRange)
        s.enumerateAttribute(.proFill, in: s.fullRange) { v, r, _ in
            guard let f = v as? ProTextFill else { return }
            if case .gradient(let g, _) = f, let c = g.stops.first { m.addTemporaryAttribute(.foregroundColor, value: c.color.ns, forCharacterRange: r) } else { m.addTemporaryAttribute(.foregroundColor, value: NSColor.white, forCharacterRange: r) }
        }
    }
    private func changed() {
        recolor(); revision += 1; onChange?(); view.needsDisplay = true
        pause?.invalidate()
        pause = Timer.scheduledTimer(withTimeInterval: 1.5, repeats: false) { [weak self] _ in MainActor.assumeIsolated { self?.save() } }
    }
    /// Puts the words into the slide: after a pause, and when typing ends.
    func save() {
        pause?.invalidate(); pause = nil
        let now = text
        guard !now.isEqual(to: saved), let editor else { return }
        saved = now
        editor.apply("Edit text") { s in s.edit(id) { e in RichText.store(now, in: &e, emptyStyle: Self.restored(view.typingAttributes)); e.raw.set(4, int: (e.raw.int(4) ?? 0) | 2); SlideEditor.settle(&e) } }
        editor.commit()
    }
    func finish() { save(); discard() }
    func discard() { pause?.invalidate(); view.delegate = nil; onChange = nil; if view.window?.firstResponder === view { view.window?.makeFirstResponder(view.superview?.superview) }; view.superview?.removeFromSuperview() }
    /// True when the stored words changed behind this session's back, for example by undo.
    func isStale(_ e: ProElement) -> Bool { RichText.plain(e) != saved.string }

    func textDidChange(_ n: Notification) { changed() }
    func textViewDidChangeSelection(_ n: Notification) { revision += 1 }
    func undoManager(for v: NSTextView) -> UndoManager? { undo }
    func textView(_ v: NSTextView, doCommandBy s: Selector) -> Bool {
        if onCommand?(s) == true { return true }
        if s == #selector(NSResponder.cancelOperation(_:)) { editor?.endTyping(); return true }
        return false
    }
}

final class TypingView: NSTextView {
    static func make() -> TypingView {
        let storage = NSTextStorage(), manager = NSLayoutManager(), box = NSTextContainer(size: CGSize(width: 100, height: 1e7))
        manager.usesFontLeading = true; box.lineFragmentPadding = 0; manager.addTextContainer(box); storage.addLayoutManager(manager)
        let v = TypingView(frame: .zero, textContainer: box)
        v.isRichText = true; v.importsGraphics = false; v.allowsUndo = true; v.drawsBackground = false; v.textContainerInset = .zero; v.isVerticallyResizable = false; v.isHorizontallyResizable = false; box.widthTracksTextView = false
        v.isAutomaticQuoteSubstitutionEnabled = false; v.isAutomaticDashSubstitutionEnabled = false; v.isAutomaticTextReplacementEnabled = false; v.isAutomaticSpellingCorrectionEnabled = false; v.isContinuousSpellCheckingEnabled = false; v.isAutomaticLinkDetectionEnabled = false
        v.insertionPointColor = .white; v.usesFontPanel = false; v.usesRuler = false; v.smartInsertDeleteEnabled = false
        v.setAccessibilityLabel("Text on the slide")
        return v
    }
    /// One click is enough, also in a window that is not in front.
    override func acceptsFirstMouse(for e: NSEvent?) -> Bool { true }
    override var mouseDownCanMoveWindow: Bool { false }
    /// Text from elsewhere takes the look of the place it is pasted into.
    override func paste(_ sender: Any?) { pasteAsPlainText(sender) }
    override func drawBackground(in r: NSRect) {
        super.drawBackground(in: r)
        guard let s = textStorage, let m = layoutManager, s.length > 0 else { return }
        let n = s.string as NSString; var i = 0, number = 0
        while i < n.length {
            let p = n.paragraphRange(for: NSRange(location: i, length: 0)); i = NSMaxRange(p)
            let a = s.attributes(at: p.location, effectiveRange: nil)
            guard let l = (a[.paragraphStyle] as? NSParagraphStyle)?.textLists.last else { number = 0; continue }
            let mark = NSAttributedString(string: l.marker(forItemNumber: max(1, l.startingItemNumber) + number), attributes: a.filter { $0.key != .paragraphStyle }); number += 1
            let g = m.glyphIndexForCharacter(at: p.location), line = m.lineFragmentRect(forGlyphAt: g, effectiveRange: nil), used = m.lineFragmentUsedRect(forGlyphAt: g, effectiveRange: nil)
            mark.draw(at: CGPoint(x: used.minX - mark.size().width - 0.25 * ((a[.font] as? NSFont)?.pointSize ?? 20), y: line.minY))
        }
    }
}
