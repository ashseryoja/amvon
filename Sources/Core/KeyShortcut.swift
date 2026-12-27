import AppKit
import Carbon.HIToolbox

/// A key with modifiers, kept as a key position so it also works while a Russian or Armenian keyboard is active.
public struct KeyShortcut: Codable, Hashable, Sendable {
    public var keyCode: UInt16, modifiers: UInt
    public init(_ keyCode: Int, _ flags: NSEvent.ModifierFlags) { self.keyCode = UInt16(keyCode); modifiers = flags.intersection([.command, .option, .control, .shift]).rawValue }
    public init(_ e: NSEvent) { self.init(Int(e.keyCode), e.modifierFlags) }
    /// True while a shortcut is being typed in, so that none is carried out.
    @MainActor public static var isRecording = false
    public var flags: NSEvent.ModifierFlags { NSEvent.ModifierFlags(rawValue: modifiers) }

    private static let functionKeys: [Int: Int] = [kVK_F1: 1, kVK_F2: 2, kVK_F3: 3, kVK_F4: 4, kVK_F5: 5, kVK_F6: 6, kVK_F7: 7, kVK_F8: 8, kVK_F9: 9, kVK_F10: 10, kVK_F11: 11, kVK_F12: 12, kVK_F13: 13, kVK_F14: 14, kVK_F15: 15, kVK_F16: 16, kVK_F17: 17, kVK_F18: 18, kVK_F19: 19, kVK_F20: 20]
    private static let named: [Int: (String, String)] = [
        kVK_Return: ("↩", "\r"), kVK_Tab: ("⇥", "\t"), kVK_Space: ("Space", " "), kVK_Delete: ("⌫", "\u{8}"), kVK_ForwardDelete: ("⌦", "\u{F728}"), kVK_LeftArrow: ("←", "\u{F702}"), kVK_RightArrow: ("→", "\u{F703}"),
        kVK_UpArrow: ("↑", "\u{F700}"), kVK_DownArrow: ("↓", "\u{F701}"), kVK_Home: ("↖", "\u{F729}"), kVK_End: ("↘", "\u{F72B}"), kVK_PageUp: ("⇞", "\u{F72C}"), kVK_PageDown: ("⇟", "\u{F72D}"),
    ]
    public var isFunctionKey: Bool { Self.functionKeys[Int(keyCode)] != nil }
    /// Bare letters and digits stay free: they start song groups and pick slides.
    public var isAllowed: Bool { (isFunctionKey || !flags.intersection([.command, .control, .option]).isEmpty) && keyCode != UInt16(kVK_Escape) && !keyName.isEmpty }
    public var worksWhileTyping: Bool { isFunctionKey || !flags.intersection([.command, .control]).isEmpty }

    public var keyName: String {
        let k = Int(keyCode)
        return Self.functionKeys[k].map { "F\($0)" } ?? Self.named[k]?.0 ?? Self.character(k)?.uppercased() ?? ""
    }
    public var title: String { [(NSEvent.ModifierFlags.control, "⌃"), (.option, "⌥"), (.shift, "⇧"), (.command, "⌘")].filter { flags.contains($0.0) }.map(\.1).joined() + keyName }
    /// The form menus use.
    public var menuKey: String {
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

public extension UIRegistry {
    /// What a shortcut does already, apart from the menu items `owner` keeps up to date with `setMenu`.
    func use(of s: KeyShortcut, except owner: String) -> String? {
        let key = s.menuKey.lowercased(), own = Set(menuItems.filter { $0.id.hasPrefix("\(owner)>") }.map { "\($0.menu)/\($0.title)" })
        func same(_ k: String, _ m: NSEvent.ModifierFlags) -> Bool {
            !k.isEmpty && k.lowercased() == key && m.intersection([.command, .option, .control, .shift]).union(k != k.lowercased() ? .shift : []) == s.flags
        }
        func search(_ menu: NSMenu) -> String? {
            for i in menu.items { if let sub = i.submenu, let t = search(sub) { return t }; if same(i.keyEquivalent, i.keyEquivalentModifierMask), !own.contains("\(menu.title)/\(i.title)") { return i.title } }
            return nil
        }
        return menuItems.first { !$0.id.hasPrefix("\(owner)>") && same($0.key, $0.modifiers) }?.title ?? NSApp?.mainMenu.flatMap(search)
    }
}
