import Foundation
import Core
import ProFormat

struct ActionError: Error, Equatable { let status: Int, message: String }

/// Turns the words of a remote request (`{"action": "next"}`) into something the app does. HTTP, WebSocket and OSC all use it.
@MainActor final class RemoteActions {
    let context: AppContext, catalog: Catalog
    init(_ c: AppContext, catalog: Catalog) { context = c; self.catalog = catalog }

    func run(_ o: [String: Any]) throws {
        guard let action = o["action"] as? String else { throw ActionError(status: 400, message: "Say which action to run") }
        let ws = context.workspace
        switch action {
        case "next": try command(.nextSlide, failure: "There is no next slide")
        case "previous": try command(.previousSlide, failure: "There is no previous slide")
        case "trigger":
            let doc = try catalog.document(text(o, "presentation"))
            let seq = doc.content.sequence(), position = o["position"] as? Int
            guard let cue = try (o["slide"] as? String) ?? position.map({ p in guard seq.indices.contains(p) else { throw missing("slide") }; return seq[p].cue.id }) ?? seq.first?.cue.id,
                  seq.contains(where: { $0.cue.id == cue }) else { throw missing("slide") }
            guard context.commands.show(cue: cue, in: doc, position: position) else { throw ActionError(status: 409, message: "This slide is turned off") }
        case "slideNumber":
            guard let doc = context.live.slide?.document.flatMap({ try? context.documents.document($0) }) ?? context.documents.current else { throw ActionError(status: 409, message: "No presentation is open") }
            let seq = doc.content.sequence(), i = (o["number"] as? Int ?? 0) - 1
            guard seq.indices.contains(i) else { throw missing("slide") }
            guard context.commands.show(cue: seq[i].cue.id, in: doc, position: i) else { throw ActionError(status: 409, message: "This slide is turned off") }
        case "clear":
            guard let l = OutputLayer(rawValue: try text(o, "layer")), l != .mask else { throw missing("layer") }
            try command(.clear(l))
        case "clearAll": try command(.clearAll)
        case "clearGroup": try command(.clearGroup(find(o, ws.clearGroups.items, \.id.uuidString, \.name, "clear group").id))
        case "look": try command(.look(find(o, ws.looks.items, \.id.uuidString, \.name, "look").id))
        case "macro": let m = try find(o, ws.macros.items, \.id, \.name, "macro"); try command(.macro(id: m.id, name: m.name))
        case "timer":
            guard let what = Command.TimerCommand(rawValue: try text(o, "do")) else { throw ActionError(status: 400, message: "Use start, stop or reset") }
            try command(.timer(find(o, ws.timers.items, \.id.uuidString, \.name, "timer").id, what))
        case "message":
            let m = try find(o, ws.messages.items, \.id.uuidString, \.name, "message"), given = o["tokens"] as? [String: Any] ?? [:]
            var tokens: [String: String] = [:]
            for t in CommandText.tokens(in: m.template) { if let v = given[t] as? String { tokens[t] = String(v.prefix(500)) } }
            try command(.message(m.id, tokens: tokens))
        case "hideMessage": try command(.hideMessage(find(o, ws.messages.items, \.id.uuidString, \.name, "message").id))
        case "prop":
            let p = try find(o, ws.props.items, \.id.uuidString, \.name, "prop")
            try command(.prop(p.id, on: o["on"] as? Bool ?? !context.live.props.contains(p.id)))
        case "stageMessage": try command(.stageMessage(String(try text(o, "text", allowsEmpty: true).prefix(500))))
        case "stageLayout":
            let l = try find(o, ws.stageLayouts.items, \.id.uuidString, \.name, "stage layout"), wanted = o["screen"] as? String
            guard let s = ws.screens.items.first(where: { $0.isStage && (wanted == nil || $0.id.uuidString == wanted || $0.name == wanted) }) else { throw missing("stage screen") }
            try command(.stageLayout(screen: s.id, layout: l.id))
        case "media", "audio":
            let audio = action == "audio", items = ws.media.items.filter { $0.isAudio == audio }.flatMap(\.items)
            let m = try find(o, items, \.id.uuidString, \.name, action); try command(audio ? .audio(m) : .media(m))
        case "transport":
            guard let layer = OutputLayer(rawValue: try text(o, "layer")), layer == .media || layer == .audio else { throw ActionError(status: 400, message: "Use the media or audio layer") }
            let seconds = (o["seconds"] as? Double).flatMap { $0.isFinite ? $0 : nil }, what: PlaybackAction
            switch try text(o, "do") {
            case "play": what = .play; case "pause": what = .pause; case "toggle": what = .toggle
            case "seek": guard let s = seconds, s >= 0 else { throw ActionError(status: 400, message: "Say where to go in seconds") }; what = .seek(s)
            case "skip": guard let s = seconds else { throw ActionError(status: 400, message: "Say how far to go in seconds") }; what = .skip(s)
            default: throw ActionError(status: 400, message: "Use play, pause, toggle, seek or skip")
            }
            guard context.playback?.perform(what, on: layer) == true else { throw ActionError(status: 409, message: "Nothing is playing on this layer") }
        case "timeline":
            try command(.timeline(presentation: catalog.document(text(o, "presentation")).url.path, play: o["play"] as? Bool ?? true), failure: "This presentation has no timeline")
        case "record": try command(.record(o["on"] as? Bool ?? !context.live.isRecording), failure: "Recording is not available")
        default: throw ActionError(status: 400, message: "Unknown action “\(action.prefix(40))”")
        }
    }
    private func command(_ c: Command, failure: String = "This cannot be done now") throws {
        guard context.commands.run(c) else { throw ActionError(status: 409, message: failure) }
    }
    private func missing(_ what: String) -> ActionError { ActionError(status: 404, message: "There is no such \(what)") }
    private func text(_ o: [String: Any], _ key: String, allowsEmpty: Bool = false) throws -> String {
        guard let s = o[key] as? String, allowsEmpty || !s.isEmpty else { throw ActionError(status: 400, message: "“\(key)” is missing") }
        return s
    }
    /// By `id`, or by `name` for controllers set up by hand.
    private func find<T>(_ o: [String: Any], _ items: [T], _ id: KeyPath<T, String>, _ name: KeyPath<T, String>, _ what: String) throws -> T {
        if let i = o["id"] as? String { if let hit = items.first(where: { $0[keyPath: id].caseInsensitiveCompare(i) == .orderedSame }) { return hit }; throw missing(what) }
        let n = try text(o, "name")
        guard let hit = items.first(where: { $0[keyPath: name].caseInsensitiveCompare(n) == .orderedSame }) else { throw missing(what) }
        return hit
    }
}
