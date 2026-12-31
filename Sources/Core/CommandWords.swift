import Foundation

// What commands are called and how they are drawn, the same in every list, menu and window.

public extension Command {
    /// What it does, in plain words. `position`: which occurrence of a slide is meant when an arrangement repeats its group.
    @MainActor func title(in c: AppContext, position: Int? = nil) -> String {
        let ws = c.workspace
        func name(_ s: String?) -> String { s.map { "“\($0)”" } ?? "that no longer exists" }
        func file(_ path: String) -> String { "“\(URL(fileURLWithPath: path).deletingPathExtension().lastPathComponent)”" }
        func item(_ m: MediaItem) -> String { m.name.isEmpty ? file(m.path) : name(m.name) }
        func inBin(_ id: UUID) -> String? { ws.media.items.lazy.flatMap(\.items).first { $0.id == id }?.name }
        func seconds(_ s: Double) -> String { let m = s / 60; return m >= 1 && m == m.rounded() ? "\(Int(m)) min" : "\(s == s.rounded() ? String(Int(s)) : String(s)) s" }
        switch self {
        case .clear(let l): return "Clear \(l.title.lowercased())"
        case .clearAll: return "Clear everything"
        case .clearGroup(let id): return "Clear group \(name(ws.clearGroups.items.first { $0.id == id }?.name))"
        case .look(let id): return "Switch to look \(name(ws.looks.items.first { $0.id == id }?.name))"
        case .stageLayout(let s, let l): return "Show stage layout \(name(ws.stageLayouts.items.first { $0.id == l }?.name)) on \(ws.screens.items.first { $0.id == s }?.name ?? "a missing screen")"
        case .macro(let id, let n): return "Run macro \(name(ws.macros.items.first { $0.id.caseInsensitiveCompare(id) == .orderedSame }?.name ?? (n.isEmpty ? nil : n)))"
        case .timer(let id, let t): return "\(t == .start ? "Start" : t == .stop ? "Stop" : "Reset") timer \(name(ws.timers.items.first { $0.id == id }?.name))"
        case .showTimer(let id, let on): return "\(on ? "Show" : "Hide") timer \(name(ws.timers.items.first { $0.id == id }?.name))"
        case .adjustTimer(let id, let by): return "\(by < 0 ? "Take \(seconds(-by)) from" : "Add \(seconds(by)) to") timer \(name(ws.timers.items.first { $0.id == id }?.name))"
        case .message, .hideMessage, .stageMessage: return "A message (no longer available)"
        case .prop(let id, let on): return "\(on ? "Show" : "Hide") prop \(name(ws.props.items.first { $0.id == id }?.name))"
        case .media(let m): return "Play media \(item(m))"
        case .audio(let m): return "Play audio \(item(m))"
        case .playlist(let id, let how): return "\(how == .play ? "Play" : "Start or stop") playlist \(name(ws.media.items.first { $0.id == id }?.name))"
        case .videoInput(let id): return "Show video input \(name(inBin(id)))"
        case .slide(let path, let cue):
            guard let u = c.locate(presentation: path), let d = try? c.documents.document(u) else { return "Show a slide from \(file(path))" }
            guard let i = d.place(of: cue, at: position) else { return "Show a deleted slide from \(file(path))" }
            return "Show \(file(path)), slide \(i + 1)"
        case .nextSlide: return "Next slide"
        case .previousSlide: return "Previous slide"
        case .timeline(let p, let play): return "\(play ? "Play" : "Pause") timeline of \(file(p))"
        case .record(let on): return on ? "Start recording" : "Stop recording"
        case .midi(let b): return "Send MIDI: \(MIDIWords.message(b))"
        }
    }
    var symbol: String {
        switch self {
        case .clear, .clearAll, .clearGroup: "xmark.circle"; case .look: "square.on.square"; case .stageLayout: "person.wave.2"; case .macro: "bolt"
        case .timer, .showTimer, .adjustTimer: "timer"; case .message, .hideMessage, .stageMessage: "circle.slash"; case .prop: "seal"; case .media: "photo.on.rectangle"; case .audio: "speaker.wave.2"; case .playlist: "headphones"; case .videoInput: "video"
        case .slide: "rectangle.on.rectangle"; case .nextSlide: "forward.end"; case .previousSlide: "backward.end"; case .timeline: "point.topleft.down.to.point.bottomright.curvepath"; case .record: "record.circle"; case .midi: "pianokeys"
        }
    }
}

public extension PresentationDocument {
    /// Where a slide stands in the running order in use, counted from 0. `position` picks one occurrence when an arrangement repeats its group, and counts only while that slide is still there.
    func place(of cue: String, at position: Int? = nil) -> Int? {
        let seq = sequence()
        return position.flatMap { seq.indices.contains($0) && seq[$0].cue.id == cue ? $0 : nil } ?? seq.firstIndex { $0.cue.id == cue }
    }
}

/// MIDI in words people use: channels and programs count from 1, notes have names.
public enum MIDIWords {
    /// Middle C is C4.
    public static func note(_ n: Int) -> String { ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"][((n % 12) + 12) % 12] + String(Int((Double(n) / 12).rounded(.down)) - 1) }
    public static func message(_ b: [UInt8]) -> String {
        guard let s = b.first else { return "empty message" }
        let channel = Int(s & 15) + 1, data = b.dropFirst().map(Int.init)
        switch (s >> 4, data.count) {
        // Many keyboards send note on with no velocity for release.
        case (8, 2),
             (9, 2) where data[1] == 0: return "release note \(note(data[0])) (\(data[0])), channel \(channel)"
        case (9, 2): return "note \(note(data[0])) (\(data[0])), velocity \(data[1]), channel \(channel)"
        case (11, 2): return "control \(data[0]) to \(data[1]), channel \(channel)"
        case (12, 1): return "program \(data[0] + 1), channel \(channel)"
        default: return b.map { String(format: "%02X", $0) }.joined(separator: " ")
        }
    }
}
