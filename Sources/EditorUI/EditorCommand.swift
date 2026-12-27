import AppKit
import Core
import ProFormat
import Render

/// Which editor the menu bar works on: the one in the window in front.
@MainActor final class EditorFocus {
    static let shared = EditorFocus()
    private struct Entry { weak var window: NSWindow?; weak var canvas: CanvasView? }
    private var entries: [Entry] = []
    private var observer: Any?
    /// Fills or empties the Object menu.
    var changed: ((SlideEditor?) -> Void)?
    private(set) weak var editor: SlideEditor?
    /// An editor may be gone before its canvas says goodbye. The menu has to hear about it all the same.
    private var hasEditor = false
    init() { observer = NotificationCenter.default.addObserver(forName: NSWindow.didBecomeKeyNotification, object: nil, queue: .main) { n in MainActor.assumeIsolated { EditorFocus.shared.update(n.object as? NSWindow) } } }
    func placed(_ c: CanvasView, in w: NSWindow?) {
        entries.removeAll { $0.canvas == nil || $0.window == nil || $0.canvas === c }
        if let w { entries.append(Entry(window: w, canvas: c)) }
        update(NSApp?.keyWindow ?? w)
    }
    private func update(_ w: NSWindow?) {
        // Panels such as popovers belong to the window they came from.
        var w = w; while let p = w?.parent { w = p }
        let e = entries.last { $0.window != nil && $0.window === w }?.canvas?.editor
        if e !== editor || hasEditor != (e != nil) { editor = e; hasEditor = e != nil; changed?(e) }
    }
}

/// Everything that can be done to objects, once: for the menu bar, the context menu and the keyboard.
@MainActor enum EditorCommand {
    struct Item { var title: String, key = "", mods: NSEvent.ModifierFlags = .command, code: UInt16? = nil, isEnabled: @MainActor (SlideEditor) -> Bool = { !$0.selection.isEmpty }, run: @MainActor (SlideEditor) -> Void }
    static let insert: [Item] = [
        Item(title: "Add text", key: "t", mods: [.command, .shift], code: 17, isEnabled: { _ in true }) { $0.insertText() },
        Item(title: "Add rectangle", isEnabled: { _ in true }) { $0.insertShape(.rectangle, name: "Rectangle") },
        Item(title: "Add image or video…", key: "m", mods: [.command, .shift], code: 46, isEnabled: { _ in true }) { MediaPicker.choose(into: $0) },
    ]
    static let arrange: [Item] = [
        Item(title: "Duplicate", key: "d", code: 2) { $0.duplicate() },
        Item(title: "Delete") { $0.delete() },
        Item(title: "Bring to front", key: "]", mods: [.command, .shift], code: 30) { $0.arrange(.front) },
        Item(title: "Bring forward", key: "]", code: 30) { $0.arrange(.forward) },
        Item(title: "Send backward", key: "[", code: 33) { $0.arrange(.backward) },
        Item(title: "Send to back", key: "[", mods: [.command, .shift], code: 33) { $0.arrange(.back) },
        Item(title: "Lock or unlock", key: "l", code: 37) { e in let on = !e.selected.allSatisfy(\.isLocked); e.applySelected(on ? "Lock" : "Unlock", includingLocked: true) { $0.isLocked = on } },
        Item(title: "Hide or show", key: "h", mods: [.command, .shift], code: 4) { e in let on = !e.selected.allSatisfy(\.isHidden); e.applySelected(on ? "Hide" : "Show", includingLocked: true) { $0.isHidden = on } },
        Item(title: "Fill slide") { $0.fillSlide() },
        Item(title: "Align left") { $0.align(.left) }, Item(title: "Align centre") { $0.align(.centerX) }, Item(title: "Align right") { $0.align(.right) },
        Item(title: "Align top") { $0.align(.top) }, Item(title: "Align middle") { $0.align(.centerY) }, Item(title: "Align bottom") { $0.align(.bottom) },
        Item(title: "Distribute horizontally", isEnabled: { $0.selection.count > 2 }) { $0.distribute(horizontally: true) }, Item(title: "Distribute vertically", isEnabled: { $0.selection.count > 2 }) { $0.distribute(horizontally: false) },
    ]
    static let style: [Item] = [
        Item(title: "Copy style", key: "c", mods: [.command, .option], code: 8) { $0.copyStyle() },
        Item(title: "Paste style", key: "v", mods: [.command, .option], code: 9, isEnabled: { !$0.selection.isEmpty && SlideEditor.copiedStyle != nil }) { $0.pasteStyle() },
    ]
    private static func toggle(_ t: NSFontTraitMask) -> @MainActor (SlideEditor) -> Void { { TextStyle.toggle(t, in: $0) } }
    static let text: [Item] = [
        Item(title: "Bold", key: "b", code: 11, run: toggle(.boldFontMask)), Item(title: "Italic", key: "i", code: 34, run: toggle(.italicFontMask)), Item(title: "Underline", key: "u", code: 32) { TextStyle.toggleLine(.underlineStyle, in: $0) },
        Item(title: "Bigger text", key: "+", code: 24) { TextStyle.resize(1.1, in: $0) }, Item(title: "Smaller text", key: "-", code: 27) { TextStyle.resize(1 / 1.1, in: $0) },
    ]
    static let view: [Item] = [
        Item(title: "Zoom in", key: "=", mods: [.command, .option], code: 24, isEnabled: { _ in true }) { $0.zoomBy(1.25) }, Item(title: "Zoom out", key: "-", mods: [.command, .option], code: 27, isEnabled: { _ in true }) { $0.zoomBy(0.8) },
        Item(title: "Fit slide", key: "0", code: 29, isEnabled: { _ in true }) { $0.zoomRequest.send(nil) },
    ]
    static var menu: [Item] { insert + arrange + style + text + view }

    /// Keys are matched by place, so they work with any keyboard layout.
    static func run(_ e: NSEvent, on editor: SlideEditor) -> Bool {
        let mods = e.modifierFlags.intersection([.command, .shift, .option, .control])
        guard let i = menu.first(where: { $0.code == e.keyCode && ($0.mods == mods || $0.key == "+" && mods == [.command, .shift]) }), i.isEnabled(editor) else { return false }
        // While typing, these belong to the words.
        if editor.typing != nil, i.title == "Duplicate" || i.title == "Delete" { return false }
        i.run(editor); editor.commit(); return true
    }
    static func perform(_ i: Item) { guard let e = EditorFocus.shared.editor, i.isEnabled(e) else { NSSound.beep(); return }; i.run(e); e.commit() }

    final class Entry: NSMenuItem {
        private let run: () -> Void
        init(_ title: String, _ key: String = "", _ mods: NSEvent.ModifierFlags = .command, enabled: Bool = true, _ run: @escaping () -> Void) { self.run = run; super.init(title: title, action: #selector(fire), keyEquivalent: key); keyEquivalentModifierMask = mods; target = self; isEnabled = enabled }
        required init(coder: NSCoder) { fatalError("not used") }
        @objc private func fire() { run() }
    }
    static func contextMenu(_ e: SlideEditor, under: [ProElement]) -> NSMenu {
        let m = NSMenu(); m.autoenablesItems = false
        func add(_ i: Item) { m.addItem(Entry(i.title, i.key, i.mods, enabled: i.isEnabled(e)) { i.run(e); e.commit() }) }
        func item(_ t: String, _ list: [Item]) -> Item? { list.first { $0.title == t } }
        if e.selection.isEmpty { insert.forEach(add); m.addItem(.separator()); m.addItem(Entry("Paste", "v") { e.paste(); e.commit() }); m.addItem(Entry("Select all", "a") { e.selectAll() }) } else {
            if e.selected.count == 1, let o = e.selected.first {
                m.addItem(Entry(o.isTextBox ? "Edit text" : "Add text to shape", "", []) { e.beginTyping(o.id) })
                if !o.isTextBox, o.fillMedia == nil { m.addItem(Entry("Edit points", "", []) { e.tool = .points(o.id) }) }
                m.addItem(.separator())
            }
            m.addItem(Entry("Cut", "x") { e.cut(); e.commit() }); m.addItem(Entry("Copy", "c") { e.copy() }); m.addItem(Entry("Paste", "v") { e.paste(); e.commit() })
            arrange.prefix(2).forEach(add); m.addItem(.separator()); arrange[2..<6].forEach(add); m.addItem(.separator()); arrange[6..<9].forEach(add); m.addItem(.separator()); style.forEach(add)
        }
        if under.count > 1 {
            let i = NSMenuItem(title: "Select", action: nil, keyEquivalent: ""), s = NSMenu(); s.autoenablesItems = false; i.submenu = s; m.addItem(.separator()); m.addItem(i)
            for o in under { let n = Entry(o.title, "", []) { e.selection = [o.id] }; n.state = e.selection.contains(o.id) ? .on : .off; s.addItem(n) }
        }
        return m
    }
}

@MainActor enum MediaPicker {
    static func choose(into e: SlideEditor) { pick(many: true) { e.insertFiles($0); e.commit() } }
    static func pick(many: Bool, _ done: @escaping ([URL]) -> Void) {
        let p = NSOpenPanel(); p.allowedContentTypes = [.image, .movie, .audiovisualContent]; p.allowsMultipleSelection = many; p.canChooseDirectories = false; p.prompt = "Add"; p.message = "The file is copied into the media folder of this workspace."
        p.begin { r in if r == .OK { MainActor.assumeIsolated { done(p.urls) } } }
    }
}
