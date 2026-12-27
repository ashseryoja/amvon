import SwiftUI
import Core

/// Click, then press the keys.
public struct ShortcutField: View {
    @Binding var shortcut: KeyShortcut?
    let user: (KeyShortcut) -> String?
    @State private var recording = false
    @State private var note: String?
    @State private var monitor: Any?
    /// `user` names what a shortcut belongs to already.
    public init(_ shortcut: Binding<KeyShortcut?>, user: @escaping (KeyShortcut) -> String?) { _shortcut = shortcut; self.user = user }
    public var body: some View {
        VStack(alignment: .trailing, spacing: DS.Space.xs) {
            HStack(spacing: DS.Space.xs) {
                Button(recording ? "Press the keys…" : shortcut?.title ?? "Add shortcut") { recording ? stop() : start() }.buttonStyle(.ds(.outline)).accessibilityLabel("Keyboard shortcut").accessibilityValue(shortcut?.title ?? "None")
                if shortcut != nil, !recording { IconButton("xmark", "Remove shortcut") { shortcut = nil; note = nil } }
            }
            if let note { Text(note).font(DS.caption).foregroundStyle(DS.warn).multilineTextAlignment(.trailing).fixedSize(horizontal: false, vertical: true) }
        }.onDisappear(perform: stop)
    }
    private func start() {
        note = nil; recording = true; KeyShortcut.isRecording = true
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { e in MainActor.assumeIsolated { take(KeyShortcut(e), escape: e.keyCode == 53) }; return nil }
    }
    private func take(_ s: KeyShortcut, escape: Bool) {
        if escape { stop(); return }
        guard s.isAllowed else { note = "Use ⌘, ⌃ or ⌥ with a key, or a function key."; return }
        if let who = user(s) { note = "\(s.title) belongs to “\(who)”."; return }
        shortcut = s; note = nil; stop()
    }
    private func stop() { if let m = monitor { NSEvent.removeMonitor(m) }; monitor = nil; if recording { recording = false; KeyShortcut.isRecording = false } }
}
