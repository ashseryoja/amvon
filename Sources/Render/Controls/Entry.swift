import AppKit
import SwiftUI

/// The text field behind every number, time and other value that is typed: one behaviour in the whole app.
/// A click or Tab chooses all of it, so typing replaces it. Return, Tab and a click anywhere else finish it, Escape takes it back, ↑ and ↓ step.
struct Entry: NSViewRepresentable {
    /// What stands there while nobody is typing.
    let shown: String
    var prompt = "", label = "", alignment = NSTextAlignment.right, fontSize = 13.0
    @Binding var isTyping: Bool
    /// Called with every letter. False: this cannot be read.
    var typed: (String) -> Void = { _ in }
    /// Takes the text over and answers with what to show now.
    let finish: (String) -> String
    /// ↑ and ↓: ±1, with ⇧ ±10. Answers with the new text; nil when there is nothing to step.
    var step: ((String, Double) -> String?)?

    func makeNSView(context: Context) -> EntryField { let f = EntryField(); f.owner = self; f.stringValue = shown; return f }
    func updateNSView(_ f: EntryField, context: Context) { f.take(self) }
    static func dismantleNSView(_ f: EntryField, coordinator: ()) { f.finishTyping() }
    func sizeThatFits(_ p: ProposedViewSize, nsView f: EntryField, context: Context) -> CGSize? {
        let natural = f.intrinsicContentSize; return CGSize(width: p.width.map { $0.isFinite ? max(0, $0) : 60 } ?? max(natural.width, 24), height: natural.height)
    }
}

final class EntryField: NSTextField, NSTextFieldDelegate {
    var owner: Entry? { didSet { dress() } }
    /// The text typing began with, for Escape.
    private var before: String?
    private var fontSize = 0.0
    private var outside: Any?

    init() {
        super.init(frame: .zero)
        isBordered = false; isBezeled = false; drawsBackground = false; focusRingType = .none; usesSingleLineMode = true; lineBreakMode = .byClipping; cell?.isScrollable = true
        delegate = self; setContentHuggingPriority(.defaultLow, for: .horizontal); setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
    }
    required init?(coder: NSCoder) { fatalError("not used") }
    private func dress() {
        guard let o = owner else { return }
        if fontSize != o.fontSize { fontSize = o.fontSize; font = DSFonts.digits(o.fontSize) } // a new field already has a font of this size, but not ours
        textColor = NSColor(DS.ink); alignment = o.alignment
        if placeholderAttributedString?.string != o.prompt { let p = NSMutableParagraphStyle(); p.alignment = o.alignment; placeholderAttributedString = NSAttributedString(string: o.prompt, attributes: [.font: DSFonts.digits(o.fontSize), .foregroundColor: NSColor(DS.ink4), .paragraphStyle: p]) }
        setAccessibilityLabel(o.label)
    }
    var isEditing: Bool { currentEditor() != nil }
    func take(_ o: Entry) { owner = o; if !isEditing, stringValue != o.shown { stringValue = o.shown } }
    /// Puts text in from outside, for example after a step, and keeps it chosen while typing.
    func show(_ s: String) { stringValue = s; if let e = currentEditor() { e.string = s; e.selectAll(nil) } }

    /// A window that opens gives the keys to its first field. Numbers do not take them then: a stray key would change one.
    private var arrived = 0.0
    override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); arrived = ProcessInfo.processInfo.systemUptime }
    override var acceptsFirstResponder: Bool { super.acceptsFirstResponder && (isEditing || ProcessInfo.processInfo.systemUptime - arrived > 0.05) }
    override func isAccessibilityFocused() -> Bool { isEditing }
    override func setAccessibilityFocused(_ on: Bool) { if on { beginTyping() } else { finishTyping() } }
    func beginTyping() { window?.makeFirstResponder(self); currentEditor()?.selectAll(nil) }

    /// Typing has just begun: the click that began it chooses everything, a later one puts the caret where it is.
    private var isFresh = false
    override func mouseDown(with e: NSEvent) {
        super.mouseDown(with: e); clickEnded()
    }
    func clickEnded() {
        if isFresh, let t = currentEditor(), t.selectedRange.length == 0 { t.selectAll(nil) } // a dragged choice stays
        isFresh = false
    }
    override func becomeFirstResponder() -> Bool {
        let old = stringValue, r = super.becomeFirstResponder(); if r { began(old) }; return r
    }
    private func began(_ old: String) {
        guard before == nil else { return }
        before = old; isFresh = true; owner?.isTyping = true
        (currentEditor() as? NSTextView)?.insertionPointColor = .white
        outside = NSEvent.addLocalMonitorForEvents(matching: [.leftMouseDown, .rightMouseDown]) { [weak self] e in MainActor.assumeIsolated { self?.clicked(e) }; return e }
    }
    func clicked(_ e: NSEvent) { if e.window !== window || !bounds.contains(convert(e.locationInWindow, from: nil)) { finishTyping() } }
    /// Ends typing as Return does: the text is taken over and the keys go back to the window.
    func finishTyping() { if isEditing, let w = window { w.makeFirstResponder(nil) } else { ended() } }
    private func ended() {
        guard before != nil else { return }
        before = nil; if let o = outside { NSEvent.removeMonitor(o) }; outside = nil
        if let o = owner { let s = o.finish(stringValue); if stringValue != s { stringValue = s }; o.isTyping = false }
    }
    override func viewWillMove(toWindow w: NSWindow?) { if w == nil { ended() }; super.viewWillMove(toWindow: w) }

    /// AppKit may start typing over without taking the keys again, so a change begins it too.
    func controlTextDidChange(_ n: Notification) { began(owner?.shown ?? stringValue); isFresh = false; owner?.typed(stringValue) }
    func controlTextDidEndEditing(_ n: Notification) { ended() }
    func control(_ c: NSControl, textView t: NSTextView, doCommandBy s: Selector) -> Bool {
        switch s {
        case #selector(NSResponder.insertNewline(_:)):
            let w = window, e = NSApp.currentEvent; finishTyping()
            if let e, e.type == .keyDown { _ = w?.performKeyEquivalent(with: e) } // the main button of a sheet
        case #selector(NSResponder.cancelOperation(_:)): if let b = before { stringValue = b; t.string = b; owner?.typed(b) }; finishTyping()
        case #selector(NSResponder.moveUp(_:)): return step(1)
        case #selector(NSResponder.moveDown(_:)): return step(-1)
        case #selector(NSResponder.moveUpAndModifySelection(_:)): return step(10)
        case #selector(NSResponder.moveDownAndModifySelection(_:)): return step(-10)
        default: return false
        }
        return true
    }
    private func step(_ by: Double) -> Bool { guard let s = owner?.step?(stringValue, by) else { return false }; show(s); return true }
}

/// The frame of a value that can be typed: the same for numbers, times and names.
struct EntryFrame: ViewModifier {
    let isTyping: Bool, isWrong: Bool, height: Double
    func body(content: Content) -> some View {
        content.frame(minHeight: height).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(isWrong ? DS.bad : isTyping ? DS.line3 : DS.line).allowsHitTesting(false) }
    }
}
