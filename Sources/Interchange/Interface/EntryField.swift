import AppKit
import SwiftUI
import Render

/// A field whose keys lead on: Tab, Return and the arrows are answered by the Bible page, not by the window.
struct EntryField: NSViewRepresentable {
    let bible: BibleModel, entry: BibleModel.Entry, text: String, label: String, placeholder: String, size: Double
    final class Box: NSTextField {
        weak var bible: BibleModel?
        var entry = BibleModel.Entry.book
        override func becomeFirstResponder() -> Bool { let r = super.becomeFirstResponder(); if r { bible?.entered(entry) }; return r }
        override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if window != nil { bible?.attach(self, entry) } }
    }
    @MainActor final class Coordinator: NSObject, NSTextFieldDelegate {
        let bible: BibleModel, entry: BibleModel.Entry
        init(_ b: BibleModel, _ e: BibleModel.Entry) { bible = b; entry = e }
        func controlTextDidChange(_ n: Notification) { if let f = n.object as? NSTextField { bible.type(f.stringValue, in: entry) } }
        func control(_ c: NSControl, textView: NSTextView, doCommandBy s: Selector) -> Bool { bible.press(s, in: entry) }
    }
    func makeCoordinator() -> Coordinator { Coordinator(bible, entry) }
    func makeNSView(context: Context) -> Box {
        let f = Box(string: text); f.bible = bible; f.entry = entry; f.delegate = context.coordinator
        f.isBordered = false; f.drawsBackground = false; f.focusRingType = .none; f.usesSingleLineMode = true; f.cell?.isScrollable = true; f.cell?.sendsActionOnEndEditing = false
        let font = NSFont(name: "Garet-Book", size: size) ?? .systemFont(ofSize: size); f.font = font; f.textColor = .white
        f.placeholderAttributedString = NSAttributedString(string: placeholder, attributes: [.font: font, .foregroundColor: NSColor(DS.ink4)]); f.setAccessibilityLabel(label)
        f.setContentHuggingPriority(.defaultLow, for: .horizontal); f.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        return f
    }
    func updateNSView(_ f: Box, context: Context) { if f.stringValue != text { f.stringValue = text } }
}
