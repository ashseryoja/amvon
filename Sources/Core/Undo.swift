import Foundation

/// One ⌘Z for the main window: it takes back whatever was changed last, in the open presentation or in the lists around it.
@MainActor public final class UndoHub {
    /// Changes to the playlists, the media and the music; see `Store.edit`.
    public let lists = UndoManager()
    private var done: [ObjectIdentifier] = [], undone: [ObjectIdentifier] = [], watcher: Any?
    public init() {
        watcher = NotificationCenter.default.addObserver(forName: .NSUndoManagerDidCloseUndoGroup, object: nil, queue: nil) { [weak self] n in
            guard Thread.isMainThread, let m = n.object as? UndoManager else { return }
            MainActor.assumeIsolated { if m.groupingLevel == 0, !m.isUndoing, !m.isRedoing { self?.note(m) } }
        }
    }
    deinit { if let watcher { NotificationCenter.default.removeObserver(watcher) } }
    private func note(_ m: UndoManager) { done.append(ObjectIdentifier(m)); undone = []; if done.count > 2000 { done.removeFirst(1000) } }
    /// `other`: the undo of the open presentation. False when there is nothing to take back.
    @discardableResult public func undo(with other: UndoManager?) -> Bool {
        guard let m = next(&done, other, \.canUndo) else { return false }
        m.undo(); undone.append(ObjectIdentifier(m)); return true
    }
    @discardableResult public func redo(with other: UndoManager?) -> Bool {
        guard let m = next(&undone, other, \.canRedo) else { return false }
        m.redo(); done.append(ObjectIdentifier(m)); return true
    }
    private func next(_ order: inout [ObjectIdentifier], _ other: UndoManager?, _ can: KeyPath<UndoManager, Bool>) -> UndoManager? {
        let all = [other, lists].compactMap { $0 }.filter { $0[keyPath: can] }
        while let id = order.popLast() { if let m = all.first(where: { ObjectIdentifier($0) == id }) { return m } }
        return all.first
    }
}
