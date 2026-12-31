import AppKit
import Core
import Render

/// Keys that drive the show. They work wherever the pointer is, unless text is being typed or a sheet is open.
@MainActor final class ShowKeys {
    private let model: ShowModel
    private var monitor: Any?
    init(_ m: ShowModel) {
        model = m
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] e in MainActor.assumeIsolated { self?.take(e) == true } ? nil : e }
    }
    deinit { if let monitor { NSEvent.removeMonitor(monitor) } }

    /// Letters and digits by position on the keyboard, so they work with a Russian or Armenian layout too.
    static let letters: [UInt16: String] = [0: "A", 11: "B", 8: "C", 2: "D", 14: "E", 3: "F", 5: "G", 4: "H", 34: "I", 38: "J", 40: "K", 37: "L", 46: "M", 45: "N", 31: "O", 35: "P", 12: "Q", 15: "R", 1: "S", 17: "T", 32: "U", 9: "V", 13: "W", 7: "X", 16: "Y", 6: "Z"]
    static let digits: [UInt16: String] = [29: "0", 18: "1", 19: "2", 20: "3", 21: "4", 23: "5", 22: "6", 26: "7", 28: "8", 25: "9", 82: "0", 83: "1", 84: "2", 85: "3", 86: "4", 87: "5", 88: "6", 89: "7", 91: "8", 92: "9"]

    func take(_ e: NSEvent, board: NSPasteboard = .general) -> Bool {
        guard model.context.ui.mode == "show", let w = model.window, e.window === w, w.attachedSheet == nil, !(w.firstResponder is NSText) else { return false }
        let held = e.modifierFlags.intersection([.command, .control, .option, .shift])
        // Control works like Command for the clipboard, unless a shortcut of the user's is on that key.
        if held == .control, [7, 8, 9].contains(e.keyCode) { return NSApp.mainMenu?.performKeyEquivalent(with: e) == true || clip(e.keyCode, board) }
        // After another mode nothing may have the keys yet: then Command-V still pastes.
        if held == .command, e.keyCode == 9, !(w.firstResponder is SlideResponder) { return clip(9, board) }
        guard e.modifierFlags.intersection([.command, .control, .option]).isEmpty else { return false }
        // A list that was clicked, such as the media, keeps the few keys it needs. A number being typed for the slides comes first.
        if model.typed.isEmpty, w.firstResponder is ListKeyView, ListKeys.key(e) != nil { return false }
        return press(e.keyCode, shift: e.modifierFlags.contains(.shift))
    }
    /// Cut, copy and paste by the place of the key.
    private func clip(_ code: UInt16, _ board: NSPasteboard) -> Bool {
        switch code {
        case 7: guard !model.selection.isEmpty else { return false }; model.cut(model.targets(), to: board)
        case 8: guard !model.selection.isEmpty else { return false }; model.copy(model.targets(), to: board)
        default: guard model.canPaste(board) else { return false }; model.paste(from: board)
        }
        return true
    }
    func press(_ code: UInt16, shift: Bool = false) -> Bool {
        switch code {
        case 49, 124, 125, 121: model.step(1); return true // Space, right, down, Page Down
        case 123, 126, 116: model.step(-1); return true    // left, up, Page Up
        case 115: if let e = model.entries.first(where: \.info.isEnabled) { model.select(e.id); model.show(e) }; return true // Home
        case 36, 76: if model.typed.isEmpty { model.showSelected() } else { model.commitNumber() }; return true
        case 53: guard !model.typed.isEmpty || model.selection.count > 1 else { return false }; model.typed = ""; if model.selection.count > 1 { model.selection = [] }; return true
        case 51, 117:
            if !model.typed.isEmpty { model.typed.removeLast() }
            else if model.side == .sidebar { model.library.deletePicked() }
            else { guard !model.selection.isEmpty else { return false }; model.delete(model.targets()) }
            return true
        default:
            guard !shift else { return false }
            if let l = Self.letters[code] { return model.press(l) }
            if let d = Self.digits[code] { if model.typed.isEmpty, model.entries.contains(where: { $0.info.hotKey == d }) { return model.press(d) }; model.type(d); return true }
            return false
        }
    }
}

/// Stands behind the slides and answers Cut, Copy, Paste and Select All while they have the focus.
final class SlideResponder: NSView, NSMenuItemValidation {
    weak var model: ShowModel?
    override var acceptsFirstResponder: Bool { true }
    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        guard let w = window else { return }
        // A new window hands its keys to the first text field it finds. Here they belong to the slides, or Space would type into the search.
        let isNew = model?.window == nil
        model?.window = w; model?.responder = self; w.initialFirstResponder = self
        DispatchQueue.main.async { [weak self] in if let self, self.window === w, isNew || w.firstResponder === w { w.makeFirstResponder(self) } }
    }
    @objc func cut(_ s: Any?) { model.map { $0.cut($0.targets()) } }
    @objc func copy(_ s: Any?) { model.map { $0.copy($0.targets()) } }
    @objc func paste(_ s: Any?) { model?.paste() }
    override func selectAll(_ s: Any?) { model?.selectAll() }
    func validateMenuItem(_ i: NSMenuItem) -> Bool {
        guard let m = model else { return false }
        switch i.action { case #selector(cut(_:)), #selector(copy(_:)): return !m.selection.isEmpty; case #selector(paste(_:)): return m.canPaste(); case #selector(selectAll(_:)): return !m.entries.isEmpty; default: return true }
    }
}
