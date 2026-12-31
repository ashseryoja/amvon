import Foundation
import Combine
import Core
import ProFormat

struct TimelineCue: Codable, Equatable, Identifiable, Sendable {
    var id = UUID(); var time: Double, command: Command
    /// Which occurrence of a slide, when an arrangement repeats its group.
    var position: Int?
    var isSlide: Bool { if case .slide = command { true } else { false } }
}
struct Timeline: Codable, Equatable, Identifiable, Sendable {
    var id = UUID()
    /// Path of the presentation, relative to the workspace when it is inside; its own identifier finds it again after a rename.
    var path: String, presentationID: String
    var cues: [TimelineCue] = [], audio: MediaItem?, audioLength: Double?, length: Double?
    var loops = false, followsTimecode = false, timecodeStart = 0.0
    /// Where it ends: as set, or after the sound and the last cue.
    var end: Double { length ?? max(audioLength ?? 0, (cues.map(\.time).max() ?? -2) + 2, 0) }
    /// How far the pointer and new cues can go: past the end, so that something can still be added there.
    var reach: Double { max(10, end * 1.05 + 2) }
    var isEmpty: Bool { cues.isEmpty && audio == nil && !followsTimecode }
}

/// Timelines of all presentations, kept in the workspace so `.pro` files stay as they are.
@MainActor final class TimelineLibrary: ObservableObject {
    let store: Store<Timeline>
    private let root: String
    private var bag: Set<AnyCancellable> = []
    init(_ ws: Workspace) {
        store = ws.list("timelines"); root = ws.root.standardizedFileURL.path + "/"
        store.objectWillChange.sink { [weak self] _ in self?.objectWillChange.send() }.store(in: &bag)
    }
    func key(_ url: URL) -> String { let p = url.standardizedFileURL.path; return p.hasPrefix(root) ? String(p.dropFirst(root.count)) : p }
    func url(_ t: Timeline) -> URL { t.path.hasPrefix("/") ? URL(fileURLWithPath: t.path) : URL(fileURLWithPath: root + t.path) }
    func find(_ url: URL, id: String) -> Timeline? {
        let k = key(url)
        if let t = store.items.first(where: { $0.path == k }) { return t }
        // Renamed or moved: the old file is gone and the identifier inside is the same.
        guard !id.isEmpty, let i = store.items.firstIndex(where: { $0.presentationID == id && !FileManager.default.fileExists(atPath: self.url($0).path) }) else { return nil }
        store.items[i].path = k
        return store.items[i]
    }
    func save(_ t: Timeline) {
        if let i = store.items.firstIndex(where: { $0.id == t.id }) { if t.isEmpty { store.items.remove(at: i) } else if store.items[i] != t { store.items[i] = t } } else if !t.isEmpty { store.items.append(t) }
    }
}
