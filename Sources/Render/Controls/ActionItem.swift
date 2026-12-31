import AppKit
import Core

/// An item of a menu that does something of ours. When the menu opens it says what it would do now, and it is grey when that is nothing.
@MainActor public final class ActionItem: NSMenuItem, NSMenuItemValidation {
    private let run: () -> Void, isReady: (() -> Bool)?, titleNow: (() -> String)?
    public init(_ title: String, _ key: String = "", _ mods: NSEvent.ModifierFlags = .command, isEnabled: (() -> Bool)? = nil, titleNow: (() -> String)? = nil, _ run: @escaping () -> Void) {
        self.run = run; isReady = isEnabled; self.titleNow = titleNow
        super.init(title: title, action: #selector(fire), keyEquivalent: key); keyEquivalentModifierMask = mods; target = self
    }
    /// What a module put into a menu of the main menu bar.
    public convenience init(_ i: UIRegistry.MenuItem) { self.init(i.title, i.key, i.modifiers, isEnabled: i.isEnabled, titleNow: i.titleNow, i.action) }
    required init(coder: NSCoder) { fatalError("not used") }
    @objc private func fire() { run() }
    public func validateMenuItem(_ i: NSMenuItem) -> Bool {
        if let now = titleNow?(), now != title { title = now }
        return isReady?() ?? true
    }
}
