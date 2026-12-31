import Foundation
import SwiftUI

/// One ⌘Z for the main window: it takes back whatever was changed last, in the open presentation or in the lists around it.
@MainActor public final class UndoHub {
    /// Changes to the playlists, the media and the music; see `Store.edit`.
    public let lists = UndoManager()
    private var done: [ObjectIdentifier] = [], undone: [ObjectIdentifier] = [], watchers: [Any] = []
    /// How often the lists were changed so far, and the change that may still go on; see `goesOn`.
    private var turn = 0, running: (key: String, at: TimeInterval, turn: Int)?
    /// Seconds; tests set their own.
    var now: () -> TimeInterval = { ProcessInfo.processInfo.systemUptime }
    private var reached: AnyObject?, acts = false, later: (waits: Bool, run: () -> Void)?
    public init() {
        func watch(_ n: Notification.Name, _ f: @escaping @MainActor (UndoHub, UndoManager) -> Void) {
            watchers.append(NotificationCenter.default.addObserver(forName: n, object: nil, queue: nil) { [weak self] n in
                guard Thread.isMainThread, let m = n.object as? UndoManager else { return }
                MainActor.assumeIsolated { if let self { f(self, m) } }
            })
        }
        watch(.NSUndoManagerDidCloseUndoGroup) { h, m in if m.groupingLevel == 0, !m.isUndoing, !m.isRedoing { h.note(m) } }
        // Other windows ask the undo of the lists itself.
        watch(.NSUndoManagerDidUndoChange) { h, m in h.went(m, from: \.done, to: \.undone) }
        watch(.NSUndoManagerDidRedoChange) { h, m in h.went(m, from: \.undone, to: \.done) }
    }
    deinit { watchers.forEach(NotificationCenter.default.removeObserver) }
    private func note(_ m: UndoManager) {
        done.append(ObjectIdentifier(m)); undone = []; if done.count > 2000 { done.removeFirst(1000) }
        // A text field has an undo of its own, which moves with every letter: only the lists count.
        guard m === lists else { return }; turn += 1
        if let l = later { if l.waits { later?.waits = false } else { later = nil; l.run() } }
    }
    private func went(_ m: UndoManager, from: ReferenceWritableKeyPath<UndoHub, [ObjectIdentifier]>, to: ReferenceWritableKeyPath<UndoHub, [ObjectIdentifier]>) {
        running = nil; if m === lists, let l = later { later = nil; l.run() }
        guard !acts, let i = self[keyPath: from].lastIndex(of: ObjectIdentifier(m)) else { return }
        self[keyPath: from].remove(at: i); self[keyPath: to].append(ObjectIdentifier(m))
    }
    /// `other`: the undo of the open presentation. False when there is nothing to take back.
    @discardableResult public func undo(with other: UndoManager?) -> Bool {
        guard let m = next(&done, other, \.canUndo) else { return false }
        acts = true; m.undo(); acts = false; undone.append(ObjectIdentifier(m)); return true
    }
    /// Takes back the last change of the lists, whatever was done in the open presentation since.
    @discardableResult public func undoLists() -> Bool { guard lists.canUndo else { return false }; lists.undo(); return true }
    @discardableResult public func redo(with other: UndoManager?) -> Bool {
        guard let m = next(&undone, other, \.canRedo) else { return false }
        acts = true; m.redo(); acts = false; done.append(ObjectIdentifier(m)); return true
    }
    private func next(_ order: inout [ObjectIdentifier], _ other: UndoManager?, _ can: KeyPath<UndoManager, Bool>) -> UndoManager? {
        let all = [other, lists].compactMap { $0 }.filter { $0[keyPath: can] }
        while let id = order.popLast() { if let m = all.first(where: { ObjectIdentifier($0) == id }) { return m } }
        return all.first
    }

    /// Runs once, when the lists are changed again or something of them is taken back.
    func whenListsChange(_ f: @escaping () -> Void) { later = (lists.groupingLevel > 0, f) }

    // MARK: What is dragged or typed
    /// The same `key` again within a second, and nothing else in between: still the same change, so there is nothing new to remember.
    func goesOn(_ key: String) -> Bool {
        let now = now()
        guard let r = running, r.key == key, now - r.at < 1, turn <= r.turn + 1, lists.canUndo, !lists.canRedo else { return false }
        running?.at = now; return true
    }
    func began(_ key: String) { running = (key, now(), turn) }
    /// What is done with one click, such as a deletion, is a step of its own, even right after a drag.
    public func step(_ change: () -> Void) { running = nil; change(); running = nil }

    /// A value outside the lists, such as a setting: `put` writes it, undo writes the old one back. `key` as in `Store.edit`.
    public func change<T: Equatable>(_ name: String, as key: String? = nil, from old: T, to new: T, _ put: @escaping @MainActor (T) -> Void) {
        guard old != new else { return }
        if let key, goesOn(key) { (reached as? Reached<T>)?.value = new; put(new); return }
        let end = Reached(new); remember(name, Reached(old), end, put); put(new); if let key { began(key); reached = end }
    }
    /// How far a change went: what is dragged on moves the end of its step, and redo goes there.
    private final class Reached<T> { var value: T; init(_ v: T) { value = v } }
    private func remember<T>(_ name: String, _ old: Reached<T>, _ new: Reached<T>, _ put: @escaping @MainActor (T) -> Void) {
        lists.registerUndo(withTarget: self) { h in MainActor.assumeIsolated { put(old.value); h.remember(name, new, old, put) } }
        lists.setActionName(name)
    }
}

public extension Store where Item: Identifiable {
    /// The same for what is dragged or typed: changes with one `key` that follow each other at once are one step of undo.
    func edit(_ name: String, _ hub: UndoHub, as key: String, _ change: (inout [Item]) -> Void) {
        let key = "\(self.name)/\(key)"
        if hub.goesOn(key) { var new = items; change(&new); if new != items { items = new }; return }
        let had = items; edit(name, hub.lists, change); if items != had { hub.began(key) }
    }
    /// Reads and writes one item, for the fields of an editor. After a deletion it keeps showing the last version and writes nothing.
    func binding(_ item: Item, _ name: String, _ hub: UndoHub) -> Binding<Item> {
        Binding { self.items.first { $0.id == item.id } ?? item } set: { new in self.edit(name, hub, as: "\(item.id)") { l in if let i = l.firstIndex(where: { $0.id == item.id }) { l[i] = new } } }
    }
}

public extension AppContext {
    /// Says what was just taken out of a list or changed there. Its button does what ⌘Z does, so the message goes as soon as something else is changed.
    func postUndoable(_ text: String) { postUndoable(text, by: undo) }
    /// The same in a window with an undo of its own.
    func postUndoable(_ text: String, by undo: UndoHub) {
        let notices = ui.notices
        notices.post(text, isError: false, button: "Undo") { [weak undo] in undo?.undoLists() }
        let id = notices.current?.id
        undo.whenListsChange { [weak notices] in if notices?.current?.id == id { notices?.current = nil } }
    }
}
