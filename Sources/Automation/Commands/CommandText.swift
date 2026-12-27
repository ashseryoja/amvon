import Foundation
import Core
import ProFormat

/// Plain names for commands, the same in every list, menu and window of this module.
@MainActor struct CommandText {
    let context: AppContext
    init(_ c: AppContext) { context = c }

    static func layer(_ l: OutputLayer) -> String {
        switch l { case .mask: "mask"; case .messages: "messages"; case .props: "props"; case .announcements: "announcements"; case .slide: "slide"; case .media: "media"; case .videoInput: "video input"; case .audio: "audio" }
    }
    func title(_ c: Command) -> String {
        let ws = context.workspace
        func name(_ s: String?) -> String { s.map { "“\($0)”" } ?? "that no longer exists" }
        switch c {
        case .clear(let l): return "Clear \(Self.layer(l))"
        case .clearAll: return "Clear everything"
        case .clearGroup(let id): return "Clear group \(name(ws.clearGroups.items.first { $0.id == id }?.name))"
        case .look(let id): return "Switch to look \(name(ws.looks.items.first { $0.id == id }?.name))"
        case .stageLayout(let s, let l): return "Show stage layout \(name(ws.stageLayouts.items.first { $0.id == l }?.name)) on \(ws.screens.items.first { $0.id == s }?.name ?? "a missing screen")"
        case .macro(let id, let n): return "Run macro \(name(ws.macros.items.first { $0.id.caseInsensitiveCompare(id) == .orderedSame }?.name ?? ws.macros.items.first { $0.name == n }?.name ?? (n.isEmpty ? nil : n)))"
        case .timer(let id, let t): return "\(t == .start ? "Start" : t == .stop ? "Stop" : "Reset") timer \(name(ws.timers.items.first { $0.id == id }?.name))"
        case .message(let id, _): return "Show message \(name(ws.messages.items.first { $0.id == id }?.name))"
        case .hideMessage(let id): return "Hide message \(name(ws.messages.items.first { $0.id == id }?.name))"
        case .prop(let id, let on): return "\(on ? "Show" : "Hide") prop \(name(ws.props.items.first { $0.id == id }?.name))"
        case .media(let m): return "Play media “\(m.name)”"
        case .audio(let m): return "Play audio “\(m.name)”"
        case .videoInput(let id): return "Show video input \(name(inputs.first { $0.id == id }?.name))"
        case .slide(let path, let cue):
            let file = URL(fileURLWithPath: path).deletingPathExtension().lastPathComponent
            guard let d = document(path) else { return "Show a slide from “\(file)”" }
            guard let i = d.content.sequence().firstIndex(where: { $0.cue.id == cue }) else { return "Show a deleted slide from “\(file)”" }
            return "Show “\(file)”, slide \(i + 1)"
        case .nextSlide: return "Next slide"
        case .previousSlide: return "Previous slide"
        case .timeline(let p, let play): return "\(play ? "Play" : "Pause") timeline of “\(URL(fileURLWithPath: p).deletingPathExtension().lastPathComponent)”"
        case .record(let on): return on ? "Start recording" : "Stop recording"
        case .midi(let b): return "Send MIDI: \(MIDIMessage(b).map(\.title) ?? "empty message")"
        case .stageMessage(let s): return s.isEmpty ? "Clear stage message" : "Stage message “\(s)”"
        }
    }
    static func symbol(_ c: Command) -> String {
        switch c {
        case .clear, .clearAll, .clearGroup: "xmark.circle"; case .look: "square.on.square"; case .stageLayout, .stageMessage: "person.wave.2"; case .macro: "square.stack.3d.up"
        case .timer: "timer"; case .message, .hideMessage: "text.bubble"; case .prop: "seal"; case .media: "photo.on.rectangle"; case .audio: "speaker.wave.2"; case .videoInput: "video"
        case .slide: "rectangle.on.rectangle"; case .nextSlide: "forward.end"; case .previousSlide: "backward.end"; case .timeline: "point.topleft.down.to.point.bottomright.curvepath"; case .record: "record.circle"; case .midi: "pianokeys"
        }
    }
    var inputs: [MediaItem] { context.workspace.media.items.flatMap(\.items).filter { $0.kind == .input } }
    func document(_ path: String) -> PresentationDocument? { FileManager.default.fileExists(atPath: path) ? try? context.documents.document(URL(fileURLWithPath: path)) : nil }

    struct Section: Identifiable { var title: String, commands: [Command]; var id: String { title } }
    /// Everything that can be picked from a list. Slides and typed text have their own fields next to it.
    func sections() -> [Section] {
        let ws = context.workspace
        return [
            Section(title: "Slides", commands: [.nextSlide, .previousSlide]),
            Section(title: "Clear", commands: [.clearAll] + ws.clearGroups.items.map { .clearGroup($0.id) } + OutputLayer.allCases.filter { $0 != .mask }.map { .clear($0) }),
            Section(title: "Macros", commands: ws.macros.items.map { .macro(id: $0.id, name: $0.name) }),
            Section(title: "Looks", commands: ws.looks.items.map { .look($0.id) }),
            Section(title: "Timers", commands: ws.timers.items.flatMap { [.timer($0.id, .start), .timer($0.id, .stop), .timer($0.id, .reset)] }),
            Section(title: "Messages", commands: ws.messages.items.flatMap { [.message($0.id, tokens: [:]), .hideMessage($0.id)] }),
            Section(title: "Props", commands: ws.props.items.flatMap { [.prop($0.id, on: true), .prop($0.id, on: false)] }),
            Section(title: "Media", commands: ws.media.items.filter { !$0.isAudio }.flatMap(\.items).filter { $0.kind != .input }.map { .media($0) }),
            Section(title: "Video inputs", commands: inputs.map { .videoInput($0.id) }),
            Section(title: "Audio", commands: ws.media.items.filter(\.isAudio).flatMap(\.items).map { .audio($0) }),
            Section(title: "Stage layouts", commands: ws.screens.items.filter(\.isStage).flatMap { s in ws.stageLayouts.items.map { .stageLayout(screen: s.id, layout: $0.id) } }),
            Section(title: "Recording", commands: [.record(true), .record(false)]),
        ].filter { !$0.commands.isEmpty }
    }
    /// `{name}` placeholders someone has to fill in; live ones are left out.
    static func tokens(in template: String) -> [String] {
        var out: [String] = [], rest = template[...]
        while let a = rest.firstIndex(of: "{"), let b = rest[a...].firstIndex(of: "}") {
            let t = String(rest[rest.index(after: a)..<b]); rest = rest[rest.index(after: b)...]
            if !t.isEmpty, t != "clock", !t.hasPrefix("clock:"), !t.hasPrefix("timer:"), !t.contains("{"), !out.contains(t) { out.append(t) }
        }
        return out
    }
}
