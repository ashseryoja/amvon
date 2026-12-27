import AppKit
import Combine
import Core

/// Shortcuts of the DJ playlists. They work in every window and also while text is being typed.
@MainActor final class DJKeys {
    enum Action: String, CaseIterable { case next, stop
        var title: String { switch self { case .next: "Next track"; case .stop: "Fade out" } } }
    struct Entry { let id: String, title: String, shortcut: KeyShortcut?, run: () -> Void }
    static let owner = "dj"
    private let engine: MediaEngine
    private var monitor: Any?, bag: Set<AnyCancellable> = [], menuState: [String] = []
    init(_ e: MediaEngine) { engine = e }

    func start() {
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] e in MainActor.assumeIsolated { self?.handle(e) == true } ? nil : e }
        Publishers.Merge(engine.context.workspace.media.objectWillChange.map { _ in }, engine.settings.objectWillChange.map { _ in })
            .receive(on: DispatchQueue.main).sink { [weak self] in self?.buildMenu() }.store(in: &bag)
        buildMenu()
    }
    var entries: [Entry] {
        let run = engine.context.commands, keys = engine.settings.value.djKeys
        return engine.library.djPlaylists.map { p in Entry(id: p.id.uuidString, title: p.name, shortcut: p.dj?.shortcut) { run.run(.playlist(p.id, .press)) } }
            + Action.allCases.map { a in Entry(id: a.rawValue, title: a.title, shortcut: keys[a.rawValue]) { [weak self] in self?.perform(a) } }
    }
    func perform(_ a: Action) {
        switch a {
        case .next: engine.step(1, on: .audio)
        case .stop: if engine.dj.current == nil { engine.context.commands.run(.clear(.audio)) } else { engine.dj.stop() }
        }
    }
    func handle(_ e: NSEvent) -> Bool {
        guard !KeyShortcut.isRecording, NSApp.modalWindow == nil else { return false }
        let s = KeyShortcut(e)
        if !s.worksWhileTyping, (NSApp.keyWindow?.firstResponder as? NSTextView)?.isEditable == true { return false }
        return trigger(s, isRepeat: e.isARepeat)
    }
    /// True when the shortcut belongs to something here. Holding the key down counts once.
    func trigger(_ s: KeyShortcut, isRepeat: Bool = false) -> Bool {
        guard let hit = entries.first(where: { $0.shortcut == s }) else { return false }
        if !isRepeat { hit.run() }
        return true
    }
    /// What uses this shortcut already.
    func user(of s: KeyShortcut, except id: String = "") -> String? { entries.first { $0.shortcut == s && $0.id != id }?.title ?? engine.context.ui.use(of: s, except: Self.owner) }
    /// ⌃1 to ⌃9, the first one that nothing uses.
    func free() -> KeyShortcut? { [18, 19, 20, 21, 23, 22, 26, 28, 25].lazy.map { KeyShortcut($0, .control) }.first { self.user(of: $0) == nil } }

    func buildMenu() {
        let list = entries, state = list.map { "\($0.id)|\($0.title)|\($0.shortcut?.title ?? "")" }
        guard state != menuState else { return }
        menuState = state
        engine.context.ui.setMenu("DJ", owner: Self.owner, list.map { e in (e.title, e.shortcut?.menuKey ?? "", e.shortcut?.flags ?? [], e.run) })
    }
}
