import AppKit
import Carbon.HIToolbox
import Combine
import Core

/// A key with modifiers, kept as a key position so it also works while a Russian or Armenian keyboard is active.
struct KeyShortcut: Codable, Hashable, Sendable {
    var keyCode: UInt16, modifiers: UInt
    init(_ keyCode: Int, _ flags: NSEvent.ModifierFlags) { self.keyCode = UInt16(keyCode); modifiers = flags.intersection([.command, .option, .control, .shift]).rawValue }
    init(_ e: NSEvent) { self.init(Int(e.keyCode), e.modifierFlags) }
    var flags: NSEvent.ModifierFlags { NSEvent.ModifierFlags(rawValue: modifiers) }

    private static let functionKeys: [Int: Int] = [kVK_F1: 1, kVK_F2: 2, kVK_F3: 3, kVK_F4: 4, kVK_F5: 5, kVK_F6: 6, kVK_F7: 7, kVK_F8: 8, kVK_F9: 9, kVK_F10: 10, kVK_F11: 11, kVK_F12: 12, kVK_F13: 13, kVK_F14: 14, kVK_F15: 15, kVK_F16: 16, kVK_F17: 17, kVK_F18: 18, kVK_F19: 19, kVK_F20: 20]
    private static let named: [Int: (String, String)] = [
        kVK_Return: ("↩", "\r"), kVK_Tab: ("⇥", "\t"), kVK_Space: ("Space", " "), kVK_Delete: ("⌫", "\u{8}"), kVK_ForwardDelete: ("⌦", "\u{F728}"), kVK_LeftArrow: ("←", "\u{F702}"), kVK_RightArrow: ("→", "\u{F703}"),
        kVK_UpArrow: ("↑", "\u{F700}"), kVK_DownArrow: ("↓", "\u{F701}"), kVK_Home: ("↖", "\u{F729}"), kVK_End: ("↘", "\u{F72B}"), kVK_PageUp: ("⇞", "\u{F72C}"), kVK_PageDown: ("⇟", "\u{F72D}"),
    ]
    var isFunctionKey: Bool { Self.functionKeys[Int(keyCode)] != nil }
    /// Bare letters and digits stay free: they start song groups and pick slides.
    var isAllowed: Bool { (isFunctionKey || !flags.intersection([.command, .control, .option]).isEmpty) && keyCode != UInt16(kVK_Escape) && !keyName.isEmpty }
    var worksWhileTyping: Bool { isFunctionKey || !flags.intersection([.command, .control]).isEmpty }

    var keyName: String {
        let k = Int(keyCode)
        return Self.functionKeys[k].map { "F\($0)" } ?? Self.named[k]?.0 ?? Self.character(k)?.uppercased() ?? ""
    }
    var title: String { [(NSEvent.ModifierFlags.control, "⌃"), (.option, "⌥"), (.shift, "⇧"), (.command, "⌘")].filter { flags.contains($0.0) }.map(\.1).joined() + keyName }
    /// The form menus use.
    var menuKey: String {
        let k = Int(keyCode)
        return Self.functionKeys[k].flatMap { UnicodeScalar(0xF703 + $0).map { String(Character($0)) } } ?? Self.named[k]?.1 ?? Self.character(k) ?? ""
    }
    /// What the key types in the Latin layout, whatever layout is active.
    private static func character(_ code: Int) -> String? {
        guard let source = TISCopyCurrentASCIICapableKeyboardLayoutInputSource()?.takeRetainedValue(), let p = TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData) else { return nil }
        let data = Unmanaged<CFData>.fromOpaque(p).takeUnretainedValue() as Data
        var dead: UInt32 = 0, length = 0, chars = [UniChar](repeating: 0, count: 4)
        let r = data.withUnsafeBytes { b in
            UCKeyTranslate(b.bindMemory(to: UCKeyboardLayout.self).baseAddress!, UInt16(code), UInt16(kUCKeyActionDisplay), 0, UInt32(LMGetKbdType()), OptionBits(kUCKeyTranslateNoDeadKeysBit), &dead, 4, &length, &chars)
        }
        let s = String(utf16CodeUnits: chars, count: length)
        return r == noErr && !s.isEmpty && s.unicodeScalars.allSatisfy({ $0.value > 32 && $0.value != 127 }) ? s : nil
    }
}

/// Runs macros and clear groups from the keyboard and lists them in the Actions menu.
@MainActor final class ShortcutCenter: ObservableObject {
    struct Entry { var id: String, title: String, shortcut: KeyShortcut?, command: Command }
    let context: AppContext, settings: LiveToolsSettings
    /// True while a shortcut is being typed in, so it is not carried out.
    var isRecording = false
    private var monitor: Any?, bag: Set<AnyCancellable> = [], menuState: [String] = []
    init(_ context: AppContext, settings: LiveToolsSettings) { self.context = context; self.settings = settings }

    func start() {
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] e in MainActor.assumeIsolated { self?.handle(e) == true } ? nil : e }
        let ws = context.workspace
        Publishers.MergeMany([ws.macros.objectWillChange.eraseToAnyPublisher(), ws.clearGroups.objectWillChange.eraseToAnyPublisher(), settings.objectWillChange.eraseToAnyPublisher()])
            .receive(on: DispatchQueue.main).sink { [weak self] _ in self?.buildMenu() }.store(in: &bag)
        buildMenu()
    }
    var clearGroups: [Entry] { context.workspace.clearGroups.items.map { Entry(id: "clear/\($0.id)", title: "Clear: \($0.name)", shortcut: settings.config.clearShortcuts[$0.id.uuidString], command: .clearGroup($0.id)) } }
    var macros: [Entry] { context.workspace.macros.items.map { Entry(id: "macro/\($0.id)", title: "Macro: \($0.name)", shortcut: settings.config.macroShortcuts[$0.id], command: .macro(id: $0.id, name: $0.name)) } }

    func handle(_ e: NSEvent) -> Bool {
        guard !isRecording, NSApp.modalWindow == nil else { return false }
        let s = KeyShortcut(e)
        if !s.worksWhileTyping, (NSApp.keyWindow?.firstResponder as? NSTextView)?.isEditable == true { return false }
        return trigger(s, isRepeat: e.isARepeat)
    }
    /// True when the shortcut belongs to something here. Holding the key down runs it once.
    func trigger(_ s: KeyShortcut, isRepeat: Bool = false) -> Bool {
        guard let hit = (clearGroups + macros).first(where: { $0.shortcut == s }) else { return false }
        if !isRepeat { context.commands.run(hit.command) }
        return true
    }
    /// Who uses this shortcut already.
    func owner(of s: KeyShortcut, except id: String) -> String? {
        if let own = (clearGroups + macros).first(where: { $0.shortcut == s && $0.id != id }) { return own.title }
        let key = s.menuKey, flags = s.flags
        func same(_ k: String, _ m: NSEvent.ModifierFlags) -> Bool {
            let shifted = k != k.lowercased()
            return !k.isEmpty && k.lowercased() == key.lowercased() && m.intersection([.command, .option, .control, .shift]).union(shifted ? .shift : []) == flags
        }
        func search(_ menu: NSMenu) -> String? {
            for i in menu.items { if let sub = i.submenu, let t = search(sub) { return t }; if same(i.keyEquivalent, i.keyEquivalentModifierMask), !i.title.hasPrefix("Clear: "), !i.title.hasPrefix("Macro: ") { return i.title } }
            return nil
        }
        return context.ui.menuItems.first { !$0.id.hasPrefix("live-tools>") && same($0.key, $0.modifiers) }?.title ?? NSApp?.mainMenu.flatMap(search)
    }
    func buildMenu() {
        let list = clearGroups + macros.filter { $0.shortcut != nil }
        let state = list.map { "\($0.id)|\($0.title)|\($0.shortcut?.title ?? "")" }
        guard state != menuState else { return }
        menuState = state
        context.ui.setMenu("Actions", owner: "live-tools", list.map { e in (e.title, e.shortcut?.menuKey ?? "", e.shortcut?.flags ?? [], { [weak self] in self?.context.commands.run(e.command) }) })
    }
}
