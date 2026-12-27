import Combine
import Foundation
import Core

/// The Look on air and the saved ones. What is on air can be changed freely; a saved Look changes only when asked,
/// and changing a saved Look never touches the screens until it is applied.
@MainActor final class LookController: ObservableObject {
    let context: AppContext
    let preferences: Store<ScreensPreferences>
    private var bag: Set<AnyCancellable> = []
    private var live: LiveState { context.live }
    private var store: Store<LookSpec> { context.workspace.looks }
    var presets: [LookSpec] { store.items }
    /// What the screens show now.
    var current: LookSpec { context.look }
    /// The saved Look that `current` started from. Nil after it was deleted.
    var preset: LookSpec? { store.items.first { $0.id == live.lookID } }
    var isEdited: Bool { live.editedLook.map { $0.id == live.lookID && $0 != preset } ?? false }

    init(_ c: AppContext, preferences p: Store<ScreensPreferences>) {
        context = c; preferences = p
        // Come back the way the last show ended.
        if let saved = p.items.first {
            if let e = saved.editedLook, e.id == saved.lookID { c.live.lookID = e.id; c.live.editedLook = e }
            else if let id = saved.lookID, c.workspace.looks.items.contains(where: { $0.id == id }) { c.live.lookID = id }
        }
        c.live.$lookID.combineLatest(c.live.$editedLook).dropFirst().receive(on: DispatchQueue.main).sink { [weak self] _ in self?.remember(); self?.objectWillChange.send() }.store(in: &bag)
        store.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.objectWillChange.send() }.store(in: &bag)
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
    @discardableResult func apply(_ id: UUID) -> Bool {
        guard store.items.contains(where: { $0.id == id }) else { return false }
        live.editedLook = nil; live.lookID = id
        return true
    }
    func editLive(_ change: (inout LookSpec) -> Void) {
        var l = current
        if live.lookID != l.id { live.lookID = l.id }
        change(&l)
        live.editedLook = l == preset ? nil : l
    }
    func revert() { live.editedLook = nil }
    func saveLive() { let l = current; if let i = store.items.firstIndex(where: { $0.id == l.id }) { store.items[i] = l } else { store.items.append(l) }; live.editedLook = nil }
    @discardableResult func saveLive(as name: String) -> UUID {
        var l = current; l.id = UUID(); l.name = free(name)
        store.items.append(l); apply(l.id)
        return l.id
    }

    // MARK: Saved Looks
    func edit(_ id: UUID, _ change: (inout LookSpec) -> Void) {
        guard let i = store.items.firstIndex(where: { $0.id == id }) else { return }
        var l = store.items[i]; change(&l)
        guard l != store.items[i] else { return }
        keepLive(id)
        store.items[i] = l
    }
    /// A new name is not a change to the picture, so it reaches the live copy too.
    func rename(_ id: UUID, _ name: String) {
        let n = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !n.isEmpty, let i = store.items.firstIndex(where: { $0.id == id }) else { return }
        if live.editedLook?.id == id { live.editedLook?.name = n }
        store.items[i].name = n
    }
    @discardableResult func create() -> UUID { let l = LookSpec(name: free("New Look")); store.items.append(l); return l.id }
    @discardableResult func duplicate(_ id: UUID) -> UUID? {
        guard let i = store.items.firstIndex(where: { $0.id == id }) else { return nil }
        var l = store.items[i]; l.id = UUID(); l.name = free(l.name + " copy")
        store.items.insert(l, at: i + 1)
        return l.id
    }
    /// The last Look stays, because something has to say what the screens show.
    func delete(_ id: UUID) { guard store.items.count > 1 else { return }; keepLive(id); store.items.removeAll { $0.id == id } }
    func move(from: IndexSet, to: Int) { store.items.move(fromOffsets: from, toOffset: to) }
    /// Before a saved Look changes under the screens, they keep a copy of how it was.
    private func keepLive(_ id: UUID) { if live.lookID == id || (live.lookID == nil && current.id == id), live.editedLook?.id != id { let l = current; live.lookID = l.id; live.editedLook = l } }
    private func free(_ name: String) -> String {
        var n = name.isEmpty ? "New Look" : name, i = 2; let base = n
        while store.items.contains(where: { $0.name == n }) { n = "\(base) \(i)"; i += 1 }
        return n
    }
    /// Asks through the command centre, so recorders and remotes hear about it.
    func use(_ id: UUID) { context.commands.run(.look(id)) }
}
extension Array {
    fileprivate mutating func move(fromOffsets o: IndexSet, toOffset t: Int) {
        let moving = o.map { self[$0] }, before = o.filter { $0 < t }.count
        for i in o.reversed() { remove(at: i) }
        insert(contentsOf: moving, at: Swift.max(0, t - before))
    }
}
