import Combine
import Foundation
import Core

/// The Look on air and the saved ones. What is on air can be changed freely; a saved Look changes only when asked,
/// and changing a saved Look never touches the screens until it is applied.
@MainActor final class LookController: ObservableObject {
    let context: AppContext
    let preferences: Store<ScreensPreferences>
    /// The saved Looks. Change one through `edit`, which keeps the screens as they are.
    let list: EditedList<LookSpec>
    private var bag: Set<AnyCancellable> = []
    private var live: LiveState { context.live }
    private var undo: UndoHub { list.undo }
    var presets: [LookSpec] { list.items }
    /// What the screens show now.
    var current: LookSpec { context.look }
    /// The saved Look that `current` started from. Nil after it was deleted.
    var preset: LookSpec? { list[live.lookID] }
    var isEdited: Bool { live.editedLook.map { $0.id == live.lookID && $0 != preset } ?? false }

    init(_ c: AppContext, preferences p: Store<ScreensPreferences>, undo: UndoHub? = nil) {
        context = c; preferences = p; list = EditedList(c.workspace.looks, "Look", undo ?? UndoHub(), keepsOne: true)
        // Come back the way the last show ended.
        if let saved = p.items.first {
            if let e = saved.editedLook, e.id == saved.lookID { c.live.lookID = e.id; c.live.editedLook = e }
            else if let id = saved.lookID, c.workspace.looks.items.contains(where: { $0.id == id }) { c.live.lookID = id }
        }
        c.live.$lookID.combineLatest(c.live.$editedLook).dropFirst().receive(on: DispatchQueue.main).sink { [weak self] _ in self?.remember(); self?.objectWillChange.send() }.store(in: &bag)
        c.workspace.looks.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.objectWillChange.send() }.store(in: &bag)
        // Applying a Look always means its saved state, also when it is the one on air with changes.
        c.commands.register { [weak self] in
            guard case .look(let id) = $0, let self else { return false }
            return self.apply(id)
        }
    }
    private func remember() {
        var p = preferences.items.first ?? ScreensPreferences()
        p.lookID = live.lookID; p.editedLook = live.editedLook.flatMap { $0.id == live.lookID ? $0 : nil }
        if preferences.items.first != p { preferences.items = [p] }
    }

    // MARK: On air
    private struct OnAir: Equatable { var id: UUID?, edited: LookSpec? }
    private var onAir: OnAir {
        get { OnAir(id: live.lookID, edited: live.editedLook) }
        set { if live.lookID != newValue.id { live.lookID = newValue.id }; if live.editedLook != newValue.edited { live.editedLook = newValue.edited } }
    }
    /// A change of what is on air. Once another Look went on air, taking the change back must not bring the old one back to the screens.
    private func put(_ new: OnAir, _ name: String, as key: String? = nil) {
        let old = onAir
        undo.change(name, as: key, from: old, to: new) { [weak self] v in if let self, [old.id, new.id].contains(self.onAir.id) { self.onAir = v } }
    }
    @discardableResult func apply(_ id: UUID) -> Bool {
        guard list[id] != nil else { return false }
        live.editedLook = nil; live.lookID = id
        return true
    }
    func editLive(_ change: (inout LookSpec) -> Void) {
        var l = current; change(&l)
        put(OnAir(id: l.id, edited: l == list[l.id] ? nil : l), "Change Look", as: "live")
    }
    func revert() { undo.step { put(OnAir(id: live.lookID, edited: nil), "Go back to the saved Look") } }
    func saveLive() {
        let l = current
        undo.step { list.store.edit("Save Look", undo.lists) { all in if let i = all.firstIndex(where: { $0.id == l.id }) { all[i] = l } else { all.append(l) } }; put(OnAir(id: live.lookID, edited: nil), "Save Look") }
    }
    @discardableResult func saveLive(as name: String) -> UUID {
        var l = current; l.id = UUID(); l.name = name.isEmpty ? "New Look" : name
        list.add(l); put(OnAir(id: l.id, edited: nil), "Save Look")
        return l.id
    }

    // MARK: Saved Looks
    func edit(_ id: UUID, _ change: (inout LookSpec) -> Void) {
        guard let was = list[id] else { return }
        var l = was; change(&l)
        guard l != was else { return }
        keepLive(id); list.change(id) { $0 = l }
    }
    /// A new name is not a change to the picture, so it reaches the live copy too.
    func rename(_ id: UUID, _ name: String) {
        list.rename(id, name)
        if var e = live.editedLook, e.id == id, let l = list[id] { e.name = l.name; put(OnAir(id: live.lookID, edited: e), "Rename Look") }
    }
    @discardableResult func create() -> UUID { list.add(LookSpec(name: "New Look")) }
    @discardableResult func duplicate(_ id: UUID) -> UUID? { list.duplicate(id) }
    /// The last Look stays, because something has to say what the screens show.
    func delete(_ id: UUID) { guard list.canDelete else { return }; keepLive(id); list.delete(id) }
    /// For what every Look says about one screen, the one on air included.
    func changeAll(_ name: String, _ change: (inout LookSpec) -> Void) {
        list.store.edit(name, undo.lists) { all in for i in all.indices { change(&all[i]) } }
        if var e = live.editedLook { change(&e); put(OnAir(id: live.lookID, edited: e), name) }
    }
    /// Before a saved Look changes under the screens, they keep a copy of how it was.
    private func keepLive(_ id: UUID) { if live.lookID == id || (live.lookID == nil && current.id == id), live.editedLook?.id != id { let l = current; put(OnAir(id: l.id, edited: l), "Change Look") } }
    /// Asks through the command centre, so recorders and remotes hear about it.
    func use(_ id: UUID) { context.commands.run(.look(id)) }
}
