import Foundation
import Core
import ProFormat

extension OutputLayer {
    var title: String {
        switch self { case .mask: "Mask"; case .timers: "Timers"; case .props: "Props"; case .announcements: "Announcements"; case .slide: "Slide"; case .media: "Media"; case .videoInput: "Video input"; case .audio: "Audio" }
    }
    /// Layers that can be cleared: a mask belongs to a look.
    static let clearable = allCases.filter { $0 != .mask }
}

/// The kinds of command, for menus and editors.
enum CommandKind: String, CaseIterable, Identifiable {
    case slide, nextSlide, previousSlide, media, audio, playlist, videoInput, prop, timer, showTimer, adjustTimer, look, stageLayout, clear, clearGroup, clearAll, macro, timeline, record, midi, retired
    var id: String { rawValue }
    /// The ones that can be added. Clear groups come only with imported macros.
    static let groups: [(title: String, kinds: [CommandKind])] = [
        ("Slides", [.slide, .nextSlide, .previousSlide, .timeline]), ("Media", [.media, .audio, .playlist, .videoInput, .record]), ("Timers and props", [.showTimer, .timer, .adjustTimer, .prop]),
        ("Screens", [.look, .stageLayout]), ("Clear", [.clear, .clearAll]), ("Control", [.macro, .midi]),
    ]
    var title: String {
        switch self {
        case .slide: "Show a slide"; case .nextSlide: "Next slide"; case .previousSlide: "Previous slide"; case .media: "Play media"; case .audio: "Play audio"; case .playlist: "DJ playlist"; case .videoInput: "Show video input"
        case .prop: "Prop"; case .timer: "Run timer"; case .showTimer: "Show timer"; case .adjustTimer: "Change timer by"; case .look: "Look"; case .stageLayout: "Stage layout"; case .retired: "No longer available"
        case .clear: "Clear layer"; case .clearGroup: "Clear group"; case .clearAll: "Clear everything"; case .macro: "Run macro"; case .timeline: "Timeline"; case .record: "Recording"; case .midi: "Send MIDI"
        }
    }
    var symbol: String {
        switch self {
        case .slide: "rectangle.on.rectangle"; case .nextSlide: "forward.end"; case .previousSlide: "backward.end"; case .media: "photo.on.rectangle"; case .audio: "speaker.wave.2"; case .playlist: "headphones"; case .videoInput: "video"
        case .retired: "circle.slash"; case .prop: "seal"; case .timer: "timer"; case .showTimer: "display"; case .adjustTimer: "goforward"; case .look: "square.grid.3x3"; case .stageLayout: "person.and.background.dotted"
        case .clear, .clearGroup, .clearAll: "xmark.circle"; case .macro: "bolt"; case .timeline: "point.topleft.down.to.point.bottomright.curvepath"; case .record: "record.circle"; case .midi: "pianokeys"
        }
    }
    /// A sensible first version, or nil when there is nothing to choose from yet; `missing` then says what to add.
    @MainActor func make(_ c: AppContext) -> Command? {
        let ws = c.workspace
        switch self {
        case .slide:
            guard let d = c.documents.current else { return .slide(presentation: "", cue: "") }
            return .slide(presentation: d.url.path, cue: c.documents.selectedCues.count == 1 ? c.documents.selectedCues.first! : d.content.sequence().first?.cue.id ?? "")
        case .nextSlide: return .nextSlide
        case .previousSlide: return .previousSlide
        case .media: return ws.media.items.lazy.filter { !$0.isAudio }.compactMap(\.items.first).first.map { .media($0) } ?? .media(MediaItem(name: "", path: "", kind: .image))
        case .audio: return ws.media.items.lazy.filter(\.isAudio).compactMap(\.items.first).first.map { .audio($0) } ?? .audio(MediaItem(name: "", path: "", kind: .audio))
        case .playlist: return DJPlaylists.list(c).first.map { .playlist($0.id, .play) }
        case .videoInput: return VideoInputs.list(c).first.map { .videoInput($0.id) }
        case .prop: return ws.props.items.first.map { .prop($0.id, on: true) }
        case .timer: return ws.timers.items.first.map { .timer($0.id, .start) }
        case .showTimer: return ws.timers.items.first.map { .showTimer($0.id, on: true) }
        case .adjustTimer: return ws.timers.items.first.map { .adjustTimer($0.id, by: 60) }
        case .retired: return nil
        case .look: return ws.looks.items.first.map { .look($0.id) }
        case .stageLayout:
            guard let s = ws.screens.items.first(where: \.isStage), let l = ws.stageLayouts.items.first else { return nil }
            return .stageLayout(screen: s.id, layout: l.id)
        case .clear: return .clear(.slide)
        case .clearGroup: return ws.clearGroups.items.first.map { .clearGroup($0.id) }
        case .clearAll: return .clearAll
        case .macro: return ws.macros.items.first.map { .macro(id: $0.id, name: $0.name) }
        case .timeline: return .timeline(presentation: c.documents.current?.url.path ?? "", play: true)
        case .record: return .record(true)
        case .midi: return .midi([0x90, 60, 100])
        }
    }
    var missing: String {
        switch self {
        case .prop: "Add a prop first"; case .timer, .showTimer, .adjustTimer: "Add a timer first"; case .videoInput: "Add a video input to the media bin first"; case .playlist: "Add a playlist in the DJ panel first"
        case .stageLayout: "Add a stage screen and a stage layout first"; case .clearGroup: "Add a clear group first"; case .look: "Add a look first"; default: "Nothing to choose from yet"
        }
    }
}

/// Video inputs the media bin knows about.
@MainActor enum VideoInputs {
    static func list(_ c: AppContext) -> [MediaItem] { c.workspace.media.items.flatMap(\.items).filter { $0.kind == .input } }
}

/// Playlists of the DJ panel.
@MainActor enum DJPlaylists {
    static func list(_ c: AppContext) -> [MediaPlaylist] { c.workspace.media.items.filter { $0.dj != nil } }
}

@MainActor extension Command {
    var kind: CommandKind {
        switch self {
        case .clear: .clear; case .clearAll: .clearAll; case .clearGroup: .clearGroup; case .look: .look; case .stageLayout: .stageLayout; case .macro: .macro; case .timer: .timer; case .showTimer: .showTimer; case .adjustTimer: .adjustTimer
        case .message, .hideMessage, .stageMessage: .retired; case .prop: .prop; case .media: .media; case .audio: .audio; case .playlist: .playlist; case .videoInput: .videoInput; case .slide: .slide
        case .nextSlide: .nextSlide; case .previousSlide: .previousSlide; case .timeline: .timeline; case .record: .record; case .midi: .midi
        }
    }
    var isMacro: Bool { if case .macro = self { true } else { false } }
    /// Running past the first or last slide is normal; the rest should be noticed.
    var failureMatters: Bool { switch self { case .nextSlide, .previousSlide, .macro: false; default: true } }
    var failureText: String {
        switch self {
        case .slide: "the slide is gone or switched off."
        case .timeline: "this presentation has no timeline."
        case .record: "recording did not respond."
        case .midi: "no MIDI output took it."
        default: "it could not be carried out."
        }
    }
    /// Why this cannot work now, or nil.
    func problem(_ c: AppContext) -> String? {
        let ws = c.workspace
        func file(_ m: MediaItem) -> String? { m.path.isEmpty ? "no file is chosen." : m.kind == .input || c.resolve(URL(fileURLWithPath: m.path)) != nil ? nil : "the file is missing." }
        func presentation(_ p: String) -> String? { p.isEmpty ? "no presentation is chosen." : FileManager.default.fileExists(atPath: p) ? nil : "the presentation file is missing." }
        switch self {
        case .clear, .clearAll, .nextSlide, .previousSlide, .record: return nil
        case .message, .hideMessage, .stageMessage: return "messages are not part of Amvon any more."
        case .playlist(let id, _): return DJPlaylists.list(c).contains { $0.id == id } ? nil : "the playlist was deleted."
        case .videoInput(let id): return VideoInputs.list(c).isEmpty || VideoInputs.list(c).contains { $0.id == id } ? nil : "the video input was deleted."
        case .clearGroup(let id): return ws.clearGroups.items.contains { $0.id == id } ? nil : "the clear group was deleted."
        case .look(let id): return ws.looks.items.contains { $0.id == id } ? nil : "the look was deleted."
        case .stageLayout(let s, let l): return !ws.screens.items.contains { $0.id == s } ? "the stage screen was deleted." : !ws.stageLayouts.items.contains { $0.id == l } ? "the stage layout was deleted." : nil
        case .macro(let id, let n): return MacroLookup.find(id: id, name: n, in: ws.macros.items) == nil ? "the macro is missing." : nil
        case .timer(let id, _), .showTimer(let id, _), .adjustTimer(let id, _): return ws.timers.items.contains { $0.id == id } ? nil : "the timer was deleted."
        case .prop(let id, _): return ws.props.items.contains { $0.id == id } ? nil : "the prop was deleted."
        case .media(let m), .audio(let m): return file(m)
        case .slide(let p, let cue): return presentation(p) ?? (cue.isEmpty ? "no slide is chosen." : nil)
        case .timeline(let p, _): return presentation(p)
        case .midi(let b): return MidiMessage(b) == nil && b.isEmpty ? "the MIDI message is empty." : nil
        }
    }
    /// Plain words for lists and reports.
    func summary(_ c: AppContext) -> String {
        let ws = c.workspace
        func q(_ s: String?) -> String { s.map { "“\($0)”" } ?? "that was deleted" }
        func file(_ p: String) -> String { p.isEmpty ? "not chosen" : "“\(URL(fileURLWithPath: p).deletingPathExtension().lastPathComponent)”" }
        switch self {
        case .clear(let l): return "Clear \(l.title.lowercased())"
        case .clearAll: return "Clear everything"
        case .clearGroup(let id): return "Clear group \(q(ws.clearGroups.items.first { $0.id == id }?.name))"
        case .look(let id): return "Look \(q(ws.looks.items.first { $0.id == id }?.name))"
        case .stageLayout(let s, let l): return "Stage layout \(q(ws.stageLayouts.items.first { $0.id == l }?.name)) on \(q(ws.screens.items.first { $0.id == s }?.name))"
        case .macro(let id, let n): return "Run macro \(q(MacroLookup.find(id: id, name: n, in: ws.macros.items)?.name ?? (n.isEmpty ? nil : n)))"
        case .timer(let id, let t): return "\(t == .start ? "Start" : t == .stop ? "Stop" : "Reset") timer \(q(ws.timers.items.first { $0.id == id }?.name))"
        case .showTimer(let id, let on): return "\(on ? "Show" : "Hide") timer \(q(ws.timers.items.first { $0.id == id }?.name))"
        case .adjustTimer(let id, let by): return "\(by < 0 ? "Take \(Lengths.text(-by)) from" : "Add \(Lengths.text(by)) to") timer \(q(ws.timers.items.first { $0.id == id }?.name))"
        case .message, .hideMessage, .stageMessage: return "A message"
        case .prop(let id, let on): return "\(on ? "Show" : "Hide") prop \(q(ws.props.items.first { $0.id == id }?.name))"
        case .media(let m): return "Play media \(m.name.isEmpty ? file(m.path) : q(m.name))"
        case .audio(let m): return "Play audio \(m.name.isEmpty ? file(m.path) : q(m.name))"
        case .playlist(let id, let how): return "\(how == .play ? "Play" : "Start or stop") playlist \(q(DJPlaylists.list(c).first { $0.id == id }?.name))"
        case .videoInput(let id): return "Show video input \(q(VideoInputs.list(c).first { $0.id == id }?.name))"
        case .slide(let p, _): return "Show a slide from \(file(p))"
        case .nextSlide: return "Next slide"
        case .previousSlide: return "Previous slide"
        case .timeline(let p, let on): return "\(on ? "Play" : "Stop") timeline of \(file(p))"
        case .record(let on): return on ? "Start recording" : "Stop recording"
        case .midi(let b): return "Send MIDI: \(MidiMessage(b)?.title ?? MidiMessage.hex(b))"
        }
    }
}

/// The three-byte messages people use; anything else is edited as bytes.
struct MidiMessage: Equatable {
    enum Kind: UInt8, CaseIterable { case noteOn = 0x90, noteOff = 0x80, controlChange = 0xB0, programChange = 0xC0
        var title: String { switch self { case .noteOn: "Note on"; case .noteOff: "Note off"; case .controlChange: "Control change"; case .programChange: "Program change" } }
        var first: String { switch self { case .noteOn, .noteOff: "Note"; case .controlChange: "Controller"; case .programChange: "Program" } }
        var second: String? { switch self { case .noteOn, .noteOff: "Velocity"; case .controlChange: "Value"; case .programChange: nil } }
    }
    var kind: Kind, channel: Int, first: Int, second: Int
    init(_ kind: Kind, channel: Int, first: Int, second: Int = 0) { self.kind = kind; self.channel = channel; self.first = first; self.second = second }
    init?(_ b: [UInt8]) {
        guard let s = b.first, let k = Kind(rawValue: s & 0xF0), b.count == (k == .programChange ? 2 : 3), b.dropFirst().allSatisfy({ $0 < 128 }) else { return nil }
        self.init(k, channel: Int(s & 0x0F) + 1, first: Int(b[1]), second: b.count > 2 ? Int(b[2]) : 0)
    }
    var bytes: [UInt8] {
        func seven(_ n: Int) -> UInt8 { UInt8(min(127, max(0, n))) }
        let head = [kind.rawValue | UInt8(min(16, max(1, channel)) - 1), seven(first)]
        return kind == .programChange ? head : head + [seven(second)]
    }
    static func noteName(_ n: Int) -> String { ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"][n %% 12] + "\(n /% 12 - 1)" }
    var title: String {
        switch kind {
        case .noteOn, .noteOff: "\(kind.title) \(first) (\(Self.noteName(first))), channel \(channel)"
        case .controlChange: "Controller \(first) = \(second), channel \(channel)"
        case .programChange: "Program \(first), channel \(channel)"
        }
    }
    static func hex(_ b: [UInt8]) -> String { b.map { String(format: "%02X", $0) }.joined(separator: " ") }
    static func bytes(hex s: String) -> [UInt8]? {
        let parts = s.split { " ,".contains($0) }.map { UInt8($0, radix: 16) }
        return parts.contains(nil) ? nil : parts.compactMap { $0 }
    }
}
