import Combine
import Foundation

/// A list kept in one file of the workspace, whoever it belongs to.
@MainActor public protocol SavedList: AnyObject {
    /// The name of its file without the ending.
    var name: String { get }
    func save()
    /// Takes over a list from elsewhere, for example from a backup, and saves it.
    func replace(with data: Data) throws
    /// Told when the file could not be read or written. What happened earlier is told at once.
    var onTrouble: ((String, URL?) -> Void)? { get set }
}

/// A list saved as one JSON file. Writes are atomic and debounced. What cannot be read is set aside, never overwritten.
@MainActor public final class Store<Item: Codable & Equatable>: ObservableObject, SavedList {
    @Published public var items: [Item] { didSet { if items != oldValue { schedule() } } }
    public let name: String
    /// Sent after the whole list was taken over from elsewhere, for owners that work with a copy of it.
    public let replaced = PassthroughSubject<Void, Never>()
    public var onTrouble: ((String, URL?) -> Void)? { didSet { if let f = onTrouble { early.forEach { f($0.0, $0.1) }; early = [] } } }
    private let url: URL
    private var pending: DispatchWorkItem?, early: [(String, URL?)] = [], isFailing = false
    /// The file is there but could not be read and not even be copied: saving would destroy it.
    private var isLocked = false
    public init(_ url: URL, defaults: [Item] = []) {
        self.url = url; name = url.deletingPathExtension().lastPathComponent
        items = defaults
        guard FileManager.default.fileExists(atPath: url.path) else { return }
        do {
            let data = try Data(contentsOf: url)
            do {
                let (list, lost) = try Reading.list(data, as: Item.self, blanks: defaults)
                items = list
                if lost > 0 { let copy = setAside(data); tell("\(lost == 1 ? "One entry" : "\(lost) entries") of “\(title)” could not be read. The file as it was is kept next to it.", copy) }
            } catch { let copy = setAside(data); tell("“\(title)” could not be read and starts afresh. The file as it was is kept next to it.", copy) }
        } catch { isLocked = true; tell("“\(title)” cannot be read right now: \(error.localizedDescription) Changes to it are not saved, so that nothing is lost.", url) }
    }
    private var title: String { let t = name.replacingOccurrences(of: "-", with: " "); return t.prefix(1).uppercased() + t.dropFirst() }
    private func tell(_ s: String, _ file: URL?) { NSLog("Amvon: %@", s); if let f = onTrouble { f(s, file) } else { early.append((s, file)) } }
    private func setAside(_ data: Data) -> URL? {
        let to = url.appendingPathExtension("unreadable-\(Int(Date().timeIntervalSince1970))")
        do { try data.write(to: to); return to } catch { isLocked = true; return nil }
    }
    private func schedule() {
        pending?.cancel()
        let work = DispatchWorkItem { [weak self] in MainActor.assumeIsolated { self?.save() } }
        pending = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.4, execute: work)
    }
    public func save() {
        pending?.cancel(); pending = nil
        guard !isLocked else { return }
        let e = JSONEncoder(); e.outputFormatting = [.prettyPrinted, .sortedKeys]
        do {
            try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            try e.encode(items).write(to: url, options: .atomic); isFailing = false
        } catch { if !isFailing { isFailing = true; tell("“\(title)” could not be saved: \(error.localizedDescription)", nil) } }
    }
    public func replace(with data: Data) throws { items = try Reading.list(data, as: Item.self).items; isLocked = false; save(); replaced.send() }
}

public extension Store where Item: Identifiable {
    /// Changes the list so that undo takes back exactly this change, even if the list went on changing meanwhile.
    func edit(_ name: String, _ undo: UndoManager, _ change: (inout [Item]) -> Void) {
        let old = items; var new = items; change(&new)
        guard new != old else { return }
        items = new; remember(old, new, name, undo)
    }
    private func remember(_ old: [Item], _ new: [Item], _ name: String, _ undo: UndoManager) {
        undo.registerUndo(withTarget: self) { [weak undo] s in MainActor.assumeIsolated { if let undo { s.takeBack(old, new, name, undo) } } }
        undo.setActionName(name)
    }
    private func takeBack(_ old: [Item], _ new: [Item], _ name: String, _ undo: UndoManager) {
        let was = Dictionary(old.map { ($0.id, $0) }) { a, _ in a }, made = Dictionary(new.map { ($0.id, $0) }) { a, _ in a }, before = items
        var now = items.filter { made[$0.id] == nil || was[$0.id] != nil }
        for (i, o) in old.enumerated() {
            if let k = now.firstIndex(where: { $0.id == o.id }) { if made[o.id] != o { now[k] = o } }
            else if made[o.id] == nil { // it was taken out: back behind the neighbour it had
                let at = old[..<i].reversed().lazy.compactMap { p in now.firstIndex { $0.id == p.id } }.first.map { $0 + 1 } ?? 0
                now.insert(o, at: at)
            }
        }
        if old.map(\.id) != new.map(\.id), was.count == made.count, Set(now.map(\.id)) == Set(was.keys) { let place = Dictionary(old.enumerated().map { ($1.id, $0) }) { a, _ in a }; now.sort { place[$0.id]! < place[$1.id]! } }
        items = now; remember(before, now, name, undo)
    }
}
