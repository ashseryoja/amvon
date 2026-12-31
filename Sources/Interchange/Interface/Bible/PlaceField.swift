import AppKit
import SwiftUI
import Render

/// A field whose keys lead on: Tab, Return and the arrows are answered by the Bible page, not by the window.
struct PlaceField: NSViewRepresentable {
    let fields: BibleFields, entry: BibleFields.Entry, text: String, label: String, placeholder: String, size: Double
    final class Box: NSTextField {
        weak var fields: BibleFields?
        var entry = BibleFields.Entry.book
        override func becomeFirstResponder() -> Bool { let r = super.becomeFirstResponder(); if r { fields?.entered(entry) }; return r }
        override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if window != nil { fields?.attach(self, entry) } }
    }
    @MainActor final class Coordinator: NSObject, NSTextFieldDelegate {
        let fields: BibleFields, entry: BibleFields.Entry
        init(_ f: BibleFields, _ e: BibleFields.Entry) { fields = f; entry = e }
        func controlTextDidChange(_ n: Notification) { if let f = n.object as? NSTextField { fields.type(f.stringValue, in: entry) } }
        func control(_ c: NSControl, textView: NSTextView, doCommandBy s: Selector) -> Bool { fields.press(s, in: entry) }
    }
    func makeCoordinator() -> Coordinator { Coordinator(fields, entry) }
    func makeNSView(context: Context) -> Box {
        let f = Box(string: text); f.fields = fields; f.entry = entry; f.delegate = context.coordinator
        f.isBordered = false; f.drawsBackground = false; f.focusRingType = .none; f.usesSingleLineMode = true; f.cell?.isScrollable = true; f.cell?.sendsActionOnEndEditing = false
        let font = FieldFont.words.of(size); f.font = font; f.textColor = .white
        f.placeholderAttributedString = NSAttributedString(string: placeholder, attributes: [.font: font, .foregroundColor: NSColor(DS.ink4)]); f.setAccessibilityLabel(label)
        f.setContentHuggingPriority(.defaultLow, for: .horizontal); f.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        return f
    }
    func updateNSView(_ f: Box, context: Context) { if f.stringValue != text { f.stringValue = text } }
}
