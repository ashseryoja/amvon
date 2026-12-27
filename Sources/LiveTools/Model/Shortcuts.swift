import AppKit
import Combine
import Core

/// Runs macros from the keyboard and lists them in the Actions menu.
@MainActor final class ShortcutCenter: ObservableObject {
    struct Entry { var id: String, title: String, shortcut: KeyShortcut?, command: Command }
    let context: AppContext, settings: LiveToolsSettings
    private var monitor: Any?, bag: Set<AnyCancellable> = [], menuState: [String] = []
    init(_ context: AppContext, settings: LiveToolsSettings) { self.context = context; self.settings = settings }

    func start() {
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] e in MainActor.assumeIsolated { self?.handle(e) == true } ? nil : e }
        let ws = context.workspace
        Publishers.MergeMany([ws.macros.objectWillChange.eraseToAnyPublisher(), settings.objectWillChange.eraseToAnyPublisher()])
            .receive(on: DispatchQueue.main).sink { [weak self] _ in self?.buildMenu() }.store(in: &bag)
        buildMenu()
    }
    var macros: [Entry] { context.workspace.macros.items.map { Entry(id: "macro/\($0.id)", title: "Macro: \($0.name)", shortcut: settings.config.macroShortcuts[$0.id], command: .macro(id: $0.id, name: $0.name)) } }

    func handle(_ e: NSEvent) -> Bool {
        guard !KeyShortcut.isRecording, NSApp.modalWindow == nil else { return false }
        let s = KeyShortcut(e)
        if !s.worksWhileTyping, (NSApp.keyWindow?.firstResponder as? NSTextView)?.isEditable == true { return false }
        return trigger(s, isRepeat: e.isARepeat)
    }
    /// True when the shortcut belongs to something here. Holding the key down runs it once.
    func trigger(_ s: KeyShortcut, isRepeat: Bool = false) -> Bool {
        guard let hit = macros.first(where: { $0.shortcut == s }) else { return false }
        if !isRepeat { context.commands.run(hit.command) }
        return true
    }
    /// Who uses this shortcut already.
    func owner(of s: KeyShortcut, except id: String) -> String? {
        if let own = macros.first(where: { $0.shortcut == s && $0.id != id }) { return own.title }
        return context.ui.use(of: s, except: "live-tools")
    }
    func buildMenu() {
        let list = macros.filter { $0.shortcut != nil }
        let state = list.map { "\($0.id)|\($0.title)|\($0.shortcut?.title ?? "")" }
        guard state != menuState else { return }
        menuState = state
        context.ui.setMenu("Actions", owner: "live-tools", list.map { e in (e.title, e.shortcut?.menuKey ?? "", e.shortcut?.flags ?? [], { [weak self] in self?.context.commands.run(e.command) }) })
    }
}
