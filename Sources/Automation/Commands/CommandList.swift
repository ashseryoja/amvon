import Foundation
import Core

/// Everything that can be picked from a list. Slides, and messages typed as bytes, have their own fields next to it. What a command is called: `Command.title(in:)`.
@MainActor struct CommandList {
    let context: AppContext
    init(_ c: AppContext) { context = c }
    struct Section: Identifiable { var title: String, commands: [Command]; var id: String { title } }
    func sections() -> [Section] {
        let ws = context.workspace, inputs = ws.media.items.flatMap(\.items).filter { $0.kind == .input }
        return [
            Section(title: "Slides", commands: [.nextSlide, .previousSlide]),
            Section(title: "Clear", commands: [.clearAll] + OutputLayer.clearable.map { .clear($0) }),
            Section(title: "Macros", commands: ws.macros.items.map { .macro(id: $0.id, name: $0.name) }),
            Section(title: "Looks", commands: ws.looks.items.map { .look($0.id) }),
            Section(title: "Timers", commands: ws.timers.items.flatMap { [.timer($0.id, .start), .timer($0.id, .stop), .timer($0.id, .reset), .showTimer($0.id, on: true), .showTimer($0.id, on: false)] }),
            Section(title: "Props", commands: ws.props.items.flatMap { [.prop($0.id, on: true), .prop($0.id, on: false)] }),
            Section(title: "Media", commands: ws.media.items.filter { !$0.isAudio }.flatMap(\.items).filter { $0.kind != .input }.map { .media($0) }),
            Section(title: "Video inputs", commands: inputs.map { .videoInput($0.id) }),
            Section(title: "Audio", commands: ws.media.items.filter(\.isAudio).flatMap(\.items).map { .audio($0) }),
            Section(title: "DJ", commands: ws.media.items.filter { $0.dj != nil }.flatMap { [.playlist($0.id, .press), .playlist($0.id, .play)] }),
            Section(title: "Stage layouts", commands: ws.screens.items.filter(\.isStage).flatMap { s in ws.stageLayouts.items.map { .stageLayout(screen: s.id, layout: $0.id) } }),
            Section(title: "Recording", commands: [.record(true), .record(false)]),
        ].filter { !$0.commands.isEmpty }
    }
}
