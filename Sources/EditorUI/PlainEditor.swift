import AppKit
import ProFormat
import Render
import SwiftUI

extension NSAttributedString {
    /// The same text after someone typed in it: what changed takes the look of its neighbour, the rest keeps its own.
    func retyped(as new: String, empty: [NSAttributedString.Key: Any]) -> NSAttributedString {
        let a = Array(string.utf16), b = Array(new.utf16); guard a != b else { return self }
        var head = 0; while head < a.count, head < b.count, a[head] == b[head] { head += 1 }
        var tail = 0; while tail < a.count - head, tail < b.count - head, a[a.count - 1 - tail] == b[b.count - 1 - tail] { tail += 1 }
        // Never cut a surrogate pair in half.
        if head > 0, UTF16.isLeadSurrogate(a[head - 1]) { head -= 1 }; if tail > 0, UTF16.isTrailSurrogate(a[a.count - tail]) { tail -= 1 }
        let gone = NSRange(location: head, length: a.count - head - tail), put = String(decoding: b[head..<(b.count - tail)], as: UTF16.self)
        let look = length == 0 ? empty : attributes(at: gone.length > 0 ? head : max(0, head - 1), effectiveRange: nil)
        let m = NSMutableAttributedString(attributedString: self); m.replaceCharacters(in: gone, with: NSAttributedString(string: put, attributes: look)); return m
    }
}

/// A plain text area that grows with its text.
struct PlainEditor: NSViewRepresentable {
    let label: String, text: String, size: Double, color: Color, minLines: Int
    var changed: (String) -> Void
    var focused: (Bool) -> Void = { _ in }
    var undo: () -> UndoManager? = { nil }

    func makeCoordinator() -> Coordinator { Coordinator(self) }
    func makeNSView(context: Context) -> Area {
        let v = Area.make(); v.delegate = context.coordinator; v.string = text; apply(v); return v
    }
    private func apply(_ v: Area) {
        let font = NSFont.systemFont(ofSize: size), p = NSMutableParagraphStyle(); p.lineSpacing = 3
        v.font = font; v.textColor = NSColor(color); v.defaultParagraphStyle = p; v.typingAttributes = [.font: font, .foregroundColor: NSColor(color), .paragraphStyle: p]
        v.textStorage?.addAttributes([.paragraphStyle: p], range: NSRange(location: 0, length: v.string.utf16.count)); v.setAccessibilityLabel(label); v.minLines = minLines
    }
    func updateNSView(_ v: Area, context: Context) {
        context.coordinator.owner = self
        if v.string != text { let s = v.selectedRange(); v.string = text; apply(v); v.setSelectedRange(NSRange(location: min(s.location, text.utf16.count), length: 0)) }
    }
    func sizeThatFits(_ p: ProposedViewSize, nsView v: Area, context: Context) -> CGSize? { let w = p.width ?? 300; return CGSize(width: w, height: v.height(for: w)) }

    final class Area: NSTextView {
        var minLines = 1
        weak var coordinator: Coordinator?
        /// ⌘Z saves the words first and leaves the undoing to the presentation.
        override var undoManager: UndoManager? { coordinator?.owner.undo() ?? super.undoManager }
        static func make() -> Area {
            let storage = NSTextStorage(), manager = NSLayoutManager(), box = NSTextContainer(size: CGSize(width: 300, height: 1e7)); box.widthTracksTextView = true; box.lineFragmentPadding = 0; manager.addTextContainer(box); storage.addLayoutManager(manager)
            let v = Area(frame: .zero, textContainer: box); v.isRichText = false; v.drawsBackground = false; v.textContainerInset = CGSize(width: 0, height: 6); v.insertionPointColor = .white; v.allowsUndo = false; v.isVerticallyResizable = false
            v.isAutomaticQuoteSubstitutionEnabled = false; v.isAutomaticDashSubstitutionEnabled = false; v.isAutomaticTextReplacementEnabled = false; v.isAutomaticSpellingCorrectionEnabled = false; return v
        }
        func height(for w: Double) -> Double {
            let t = NSTextStorage(attributedString: textStorage ?? NSAttributedString()), m = NSLayoutManager(), box = NSTextContainer(size: CGSize(width: max(w, 20), height: 1e7)); box.lineFragmentPadding = 0; m.addTextContainer(box); t.addLayoutManager(m); m.ensureLayout(for: box)
            let line = m.defaultLineHeight(for: font ?? .systemFont(ofSize: 13)) + 3
            return ceil(max(m.usedRect(for: box).height, m.extraLineFragmentRect.maxY, line * Double(minLines))) + 14
        }
        override func becomeFirstResponder() -> Bool { let r = super.becomeFirstResponder(); if r { coordinator?.owner.focused(true) }; return r }
        override func resignFirstResponder() -> Bool { let r = super.resignFirstResponder(); if r { coordinator?.owner.focused(false) }; return r }
        override func paste(_ sender: Any?) { pasteAsPlainText(sender) }
        override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); coordinator = delegate as? Coordinator }
    }
    final class Coordinator: NSObject, NSTextViewDelegate {
        var owner: PlainEditor
        init(_ o: PlainEditor) { owner = o }
        func textDidChange(_ n: Notification) { if let v = n.object as? NSTextView { owner.changed(v.string) } }
    }
}

/// Saves words still being typed before the presentation undoes, so the last typing is what goes first.
final class FlushingUndo: UndoManager, @unchecked Sendable {
    private let flush: @MainActor () -> Void
    init(_ f: @escaping @MainActor () -> Void) { flush = f; super.init() }
    override var canUndo: Bool { MainActor.assumeIsolated { flush() }; return false }
    override var canRedo: Bool { MainActor.assumeIsolated { flush() }; return false }
}
