import Core
import Foundation
import ProFormat

/// What timers, props and macros have in common: a name, a place in their list, and a collection. Timers have no collections.
protocol LiveItem: Codable, Identifiable, Equatable { var key: String { get set }; var name: String { get set }; var collection: String { get set } }
extension TimerSpec: LiveItem { var key: String { get { id.uuidString } set { if let u = UUID(uuidString: newValue) { id = u } } }; var collection: String { get { "" } set {} } }
extension PropSpec: LiveItem { var key: String { get { id.uuidString } set { if let u = UUID(uuidString: newValue) { id = u } } } }
extension MacroSpec: LiveItem { var key: String { get { id } set { id = newValue } } }

/// One of the three lists, for everything that works the same in all of them. ⌘Z takes back every change.
@MainActor protocol LiveList: AnyObject {
    associatedtype Item: LiveItem
    var items: [Item] { get }
    func edit(_ name: String, _ undo: UndoManager, _ change: (inout [Item]) -> Void)
}
extension Store: LiveList where Item: LiveItem {}
extension LiveList {
    var names: [String] { items.map(\.name) }
    /// The collections in use, in the order of the items.
    var collections: [String] { items.map(\.collection) }
    func name(_ key: String) -> String? { items.first { $0.key == key }?.name }
    func remove(_ key: String, _ name: String, _ undo: UndoManager) { edit(name, undo) { $0.removeAll { $0.key == key } } }
    func duplicate(_ key: String, as new: String, _ name: String, _ undo: UndoManager) {
        edit(name, undo) { l in guard let i = l.firstIndex(where: { $0.key == key }) else { return }; var n = l[i]; n.key = new; n.name = Self.free("\(n.name) copy", l.map(\.name)); l.insert(n, at: i + 1) }
    }
    /// In front of `other`, or last. With `collection` it changes over to that one.
    func move(_ key: String, before other: String?, into collection: String? = nil, _ name: String, _ undo: UndoManager) {
        edit(name, undo) { l in
            guard let i = l.firstIndex(where: { $0.key == key }) else { return }
            if let collection { l[i].collection = collection }
            guard key != other else { return }
            let x = l.remove(at: i); l.insert(x, at: other.flatMap { o in l.firstIndex { $0.key == o } } ?? l.count)
        }
    }
    func renameCollection(_ old: String, _ new: String, _ name: String, _ undo: UndoManager) { edit(name, undo) { l in for i in l.indices where l[i].collection == old { l[i].collection = new } } }
    /// `base`, or with a number when that is taken.
    static func free(_ base: String, _ used: [String]) -> String { var n = 2, name = base; while used.contains(name) { name = "\(base) \(n)"; n += 1 }; return name }
}

extension Router.Section {
    /// Where the order of the collections is kept. Timers have none.
    var order: WritableKeyPath<LiveToolsConfig, [String]>? { switch self { case .timers: nil; case .props: \.propCollections; case .macros: \.macroCollections } }
}

extension LiveTools {
    private var ws: Workspace { context.workspace }
    private var undo: UndoHub { context.undo }
    func list(_ s: Router.Section) -> any LiveList { switch s { case .timers: ws.timers; case .props: ws.props; case .macros: ws.macros } }

    // MARK: Adding
    func newTimer() -> TimerSpec {
        let d = settings.config.defaults
        var t = TimerSpec(name: Store<TimerSpec>.free("Timer", ws.timers.names), kind: .countdown(seconds: d.timerSeconds)); t.allowsOverrun = d.timerOverrun
        return t
    }
    @discardableResult func addTimer(_ given: TimerSpec? = nil) -> UUID {
        var t = given ?? newTimer(); let name = t.name.trimmingCharacters(in: .whitespacesAndNewlines); t.name = name.isEmpty ? newTimer().name : name
        ws.timers.edit("Add timer", undo.lists) { $0.append(t) }; return t.id
    }
    @discardableResult func addProp(_ name: String, _ slide: ProSlide) -> UUID {
        let d = settings.config.defaults
        var p = PropSpec(name: Store<PropSpec>.free(name, ws.props.names), slide: slide.raw.encoded()); p.transition = d.propTransition; p.autoClearAfter = d.propAutoClear
        if let c = settings.config.propCollections.first ?? ws.props.items.last?.collection { p.collection = c }
        ws.props.edit("Add prop", undo.lists) { $0.append(p) }; return p.id
    }
    /// `id` and `name` are given when a song already refers to a macro nobody has.
    @discardableResult func addMacro(id: String? = nil, name: String? = nil, collection: String? = nil) -> String {
        var m = MacroSpec(name: name.flatMap { $0.isEmpty ? nil : $0 } ?? Store<MacroSpec>.free("Macro", ws.macros.names)); m.symbol = "bolt"; m.color = ProColor(0.55, 0.62, 0.95)
        if let id, !id.isEmpty { m.id = id }
        if let c = collection ?? settings.config.macroCollections.first ?? ws.macros.items.last?.collection { m.collection = c }
        ws.macros.edit("Add macro", undo.lists) { $0.append(m) }; return m.id
    }

    // MARK: The same for all three
    func duplicate(_ s: Router.Section, _ id: String) {
        let key = UUID().uuidString, name = "Duplicate \(s.one)"
        undo.step {
            list(s).duplicate(id, as: key, name, undo.lists)
            if s == .timers { settings.edit(name, \.timerStyles[key], to: settings.config.timerStyles[id]) }
        }
        router.selection[s] = key
    }
    /// With its own look or shortcut, which come back with it.
    func delete(_ i: Router.Item) {
        let name = "Delete \(i.section.one)", was = self.name(i)
        undo.step {
            switch i.section {
            case .timers: settings.edit(name, \.timerStyles[i.id], to: nil)
            case .macros: settings.edit(name, \.macroShortcuts[i.id], to: nil)
            case .props: break
            }
            list(i.section).remove(i.id, name, undo.lists)
        }
        engine.update()
        context.postUndoable("Deleted “\(was)”.")
    }
    func name(_ i: Router.Item) -> String { list(i.section).name(i.id) ?? "" }
    func move(_ s: Router.Section, _ id: String, before other: String?, into collection: String? = nil) { undo.step { list(s).move(id, before: other, into: collection, "Move \(s.one)", undo.lists) } }
    /// How many macros would lose a step.
    func uses(_ i: Router.Item) -> Int {
        ws.macros.items.filter { m in !(i.section == .macros && m.id == i.id) && m.commands.contains { c in
            switch (i.section, c) {
            case (.timers, .timer(let id, _)), (.timers, .showTimer(let id, _)), (.timers, .adjustTimer(let id, _)), (.props, .prop(let id, _)): id.uuidString == i.id
            case (.macros, .macro(let id, let n)): MacroLookup.find(id: id, name: n, in: ws.macros.items)?.id == i.id
            default: false
            }
        } }.count
    }

    // MARK: Collections
    /// The user's order first, then any others as they come. Timers are one list without a name.
    func collections(_ s: Router.Section) -> [String] { s.order.map { Collections.names(list(s).collections, order: settings.config[keyPath: $0]) } ?? [""] }
    /// A name that exists already joins both.
    func renameCollection(_ s: Router.Section, _ old: String, to new: String, _ name: String = "Rename collection") {
        guard let order = s.order, !new.isEmpty, new != old else { return }
        var seen: Set<String> = []
        undo.step {
            settings.edit(name, order, to: collections(s).map { $0 == old ? new : $0 }.filter { seen.insert($0).inserted })
            list(s).renameCollection(old, new, name, undo.lists)
        }
    }
    /// Where the items of a collection go when it is removed: to the one above it, or below the first.
    func neighbour(of c: String, _ s: Router.Section) -> String? { let l = collections(s); guard l.count > 1, let i = l.firstIndex(of: c) else { return nil }; return i > 0 ? l[i - 1] : l[1] }
    func removeCollection(_ s: Router.Section, _ c: String) {
        guard let order = s.order, let n = neighbour(of: c, s) else { return }
        undo.step {
            settings.edit("Remove collection", order, to: collections(s).filter { $0 != c })
            list(s).renameCollection(c, n, "Remove collection", undo.lists)
        }
        context.postUndoable("Removed the collection “\(c)”.")
    }
    func raiseCollection(_ s: Router.Section, _ c: String) {
        var o = collections(s); guard let order = s.order, let i = o.firstIndex(of: c), i > 0 else { return }
        o.swapAt(i, i - 1); undo.step { settings.edit("Move collection", order, to: o) }
    }

    // MARK: The slide editor
    func openLookInEditor(_ open: (String, ProSlide, @escaping (ProSlide) -> Void) -> Void) {
        let s = TimerArt.shown(TimerArt.slide(settings.config.timerLook, on: PropArt.canvas(context)), TimerArt.sample)
        open("Timer look", s) { [settings] new in settings.edit("Change timer look", \.timerLook.slide, as: "slide", to: TimerArt.repaired(new).raw.encoded()) }
    }
    func openInEditor(_ p: PropSpec, _ open: (String, ProSlide, @escaping (ProSlide) -> Void) -> Void) {
        let prop = ws.props.binding(p, "Change prop", undo)
        open(p.name, PropArt.slide(p.slide)) { prop.wrappedValue.slide = $0.raw.encoded() }
    }
}
