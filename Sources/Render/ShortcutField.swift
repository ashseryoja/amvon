import SwiftUI
import Core

/// Click, then press the keys. It listens only until then: a click anywhere else, Escape or another window end it, and the keys belong to the show again.
public struct ShortcutField: View {
    @Binding var shortcut: KeyShortcut?
    let user: (KeyShortcut) -> String?
    @State private var note: String?
    @StateObject private var ear = ShortcutEar()
    /// `user` names what a shortcut belongs to already.
    public init(_ shortcut: Binding<KeyShortcut?>, user: @escaping (KeyShortcut) -> String?) { _shortcut = shortcut; self.user = user }
    public var body: some View {
        VStack(alignment: .trailing, spacing: DS.Space.xs) {
            HStack(spacing: DS.Space.xs) {
                Button(ear.isListening ? "Press the keys…" : shortcut?.title ?? "Add shortcut") { if !ear.wasJustEnded { note = nil; ear.start(take) } }.buttonStyle(.ds(.outline)).accessibilityLabel("Keyboard shortcut").accessibilityValue(shortcut?.title ?? "None")
                if shortcut != nil, !ear.isListening { IconButton("xmark", "Remove shortcut") { shortcut = nil; note = nil } }
            }
            if let note { Text(note).font(DS.caption).foregroundStyle(DS.warn).multilineTextAlignment(.trailing).fixedSize(horizontal: false, vertical: true) }
        }.onDisappear { ear.stop() }.onChange(of: ear.isListening) { if !ear.isListening { note = nil } }
    }
    /// True when that was a shortcut, so that listening ends.
    private func take(_ s: KeyShortcut) -> Bool {
        guard s.isAllowed else { note = "Use ⌘, ⌃ or ⌥ with a key, or a function key."; return false }
        if let who = user(s) { note = "\(s.title) belongs to “\(who)”."; return false }
        shortcut = s; note = nil; return true
    }
}
/// Takes every key while a shortcut is being chosen, in the window where that was started.
@MainActor final class ShortcutEar: ObservableObject {
    @Published private(set) var isListening = false
    private var monitor: Any?, watch: NSObjectProtocol?, take: (KeyShortcut) -> Bool = { _ in false }, endedAt = 0.0
    /// The click that ended it may have been one on the button itself, which must not start it again.
    var wasJustEnded: Bool { ProcessInfo.processInfo.systemUptime - endedAt < 0.4 }
    func start(_ take: @escaping (KeyShortcut) -> Bool) {
        guard !isListening else { return stop() }
        self.take = take; isListening = true; KeyShortcut.isRecording = true
        monitor = NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .leftMouseDown, .rightMouseDown]) { [weak self] e in MainActor.assumeIsolated { self?.hear(e) == true } ? nil : e }
        watch = NotificationCenter.default.addObserver(forName: NSWindow.didResignKeyNotification, object: nil, queue: .main) { [weak self] _ in MainActor.assumeIsolated { self?.stop() } }
    }
    /// True when the event goes no further. Clicks do what they are meant to.
    func hear(_ e: NSEvent) -> Bool {
        guard isListening else { return false }
        guard e.type == .keyDown else { endedAt = ProcessInfo.processInfo.systemUptime; stop(); return false }
        if e.keyCode == 53 || take(KeyShortcut(e)) { stop() }
        return true
    }
    func stop() {
        if let monitor { NSEvent.removeMonitor(monitor) }; if let watch { NotificationCenter.default.removeObserver(watch) }
        monitor = nil; watch = nil; take = { _ in false }
        if isListening { isListening = false; KeyShortcut.isRecording = false }
    }
}
