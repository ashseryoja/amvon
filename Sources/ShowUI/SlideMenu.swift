import AppKit
import Core
import ProFormat
import Render
import SwiftUI
import UniformTypeIdentifiers

/// Everything that can be done with the clicked slide, or with the selection when it holds the clicked slide.
struct SlideMenu: View {
    let model: ShowModel, id: String
    var body: some View {
        let ids = model.targets(id), entry = model.entry(id), many = ids.count > 1, infos = model.entries.filter { ids.contains($0.cueID) }.map(\.info)
        if let entry {
            Button("Show now") { model.show(entry) }.disabled(!entry.info.isEnabled)
            Button("Show as announcement") { model.show(entry, asAnnouncement: true) }.disabled(!entry.info.isEnabled)
            Divider()
            Button("Edit slide") { model.selection = [id]; model.context.ui.mode = "edit" }.disabled(!model.context.ui.entries(.mode).contains { $0.id == "edit" })
            Button("Add slide after") { model.addSlide(after: id) }
            Button("Cut") { model.cut(ids) }
            Button("Copy") { model.copy(ids) }
            Button("Paste after") { model.paste(after: id) }.disabled(!model.canPaste())
            Button(many ? "Duplicate slides" : "Duplicate slide") { model.duplicate(ids) }
            Button(many ? "Delete slides" : "Delete slide", role: .destructive) { model.delete(ids) }
            Button(infos.contains(where: \.isEnabled) ? "Disable" : "Enable") { model.toggleEnabled(ids) }
            Divider()
            Menu("Group") { GroupChoice(model: model, ids: ids); Divider(); GroupMenu(model: model, group: entry.group) }
            Menu("Label") {
                Button("None") { model.setLabel(nil, ids) }
                ForEach(model.context.workspace.slideLabels.items, id: \.self) { l in Button { model.setLabel(ProLabel(l.name, color: l.color), ids) } label: { Label { Text(l.name) } icon: { swatch(l.color) } } }
                Divider()
                Button("Other…") { model.present(.name(NameRequest(title: "Slide label", text: entry.info.label?.text ?? "", button: "Set") { model.setLabel(ProLabel($0, color: entry.info.label?.color), ids) })) }
            }
            Button("Hot key…") { model.present(.hotKey(HotKeyRequest(title: many ? "Key for these slides" : "Key for this slide", current: entry.info.cue.hotKey) { model.setHotKey($0, ids) })) }
            Menu("Transition") { TransitionChoice(current: entry.info.transition, inherited: "Same as presentation") { model.setTransition($0, ids) } }
            Button("Auto-advance…") { model.present(.advance(ids)) }
            Divider()
            Menu("Add action") { ActionChoice(model: model, ids: ids) }
            if !infos.allSatisfy(\.badges.isEmpty) {
                Menu("Actions on this slide") {
                    ForEach(entry.info.badges) { b in
                        Menu { Button(b.isEnabled ? "Switch off" : "Switch on") { model.toggleAction(b.id, in: entry.cueID) }; Button("Remove") { model.removeAction(b.id, from: entry.cueID) } } label: { Label(b.title + (b.isEnabled ? "" : " (off)"), systemImage: b.symbol) }
                    }
                    Divider()
                    Button(many ? "Remove all from \(ids.count) slides" : "Remove all") { model.removeActions(ids) }
                }
            }
        }
    }
}
/// The workspace's list of group names, plus one of your own.
struct GroupChoice: View {
    let model: ShowModel, ids: Set<String>
    var body: some View {
        ForEach(model.context.workspace.groupColors.items, id: \.self) { g in Button { model.assign(ids, to: g) } label: { Label { Text(g.name) } icon: { swatch(g.color) } } }
        Button("Other…") { model.present(.name(NameRequest(title: "New group", text: "", button: "Create") { model.assign(ids, to: NamedColor($0, ProColor(0.42, 0.45, 0.50))) })) }
    }
}
struct GroupMenu: View {
    let model: ShowModel, group: SlideEntry.Group
    var body: some View {
        Button("Rename group…") { model.present(.name(NameRequest(title: "Rename group", text: group.name, button: "Rename") { n in model.edit("Rename group") { $0.changeGroup(group.id) { $0.restyle(NamedColor(n, group.color ?? .white, key: group.key)) } } })) }
        Menu("Group colour") { ForEach(model.context.workspace.groupColors.items, id: \.self) { g in Button { model.edit("Change group colour") { $0.changeGroup(group.id) { $0.color = g.color } } } label: { Label { Text(g.name) } icon: { swatch(g.color) } } } }
        Button("Group key…") { model.present(.hotKey(HotKeyRequest(title: "Key for “\(group.name)”", current: group.key.flatMap(ProKey.code)) { k in model.edit("Change group key") { $0.changeGroup(group.id) { $0.hotKey = k } } })) }
        Button("Select group") { if let e = model.entries.first(where: { $0.group.occurrence == group.occurrence }) { model.selectGroup(e) } }
        Button("Duplicate group") { var made: [String] = []; model.edit("Duplicate group") { made = $0.duplicateGroup(group.id) }; model.selectCues(made) }
        if model.arrangementID != nil { Button("Remove from arrangement") { model.removeFromArrangement(group.occurrence) } }
        Button("Delete group", role: .destructive) { model.edit("Delete group") { $0.deleteGroup(group.id) } }
    }
}
struct TransitionChoice: View {
    let current: Core.Transition?, inherited: String?, choose: (Core.Transition?) -> Void
    var body: some View {
        if let inherited { Button(inherited) { choose(nil) }; Divider() }
        ForEach(Core.Transition.Kind.allCases, id: \.self) { k in
            Button { choose(Core.Transition(k, duration: k == .cut ? 0 : current.flatMap { $0.duration > 0 ? $0.duration : nil } ?? 0.5)) } label: { if current?.kind == k { Label(k.title, systemImage: "checkmark") } else { Text(k.title) } }
        }
        Divider()
        Menu("Duration") { ForEach([0.2, 0.3, 0.5, 0.75, 1, 1.5, 2, 3], id: \.self) { s in
            Button { choose(Core.Transition(current.map { $0.kind == .cut ? .dissolve : $0.kind } ?? .dissolve, duration: s)) } label: { let t = "\(s.formatted()) s"; if current?.duration == s { Label(t, systemImage: "checkmark") } else { Text(t) } }
        } }
    }
}
/// Every kind of action a slide can carry, filled from the workspace's own lists.
struct ActionChoice: View {
    let model: ShowModel, ids: Set<String>
    var body: some View {
        let ws = model.context.workspace
        Button { chooseMedia() } label: { Label("Picture, video or sound…", systemImage: "photo.on.rectangle") }
        list("Macro", "square.stack.3d.up", ws.macros.items.map { (.macro(id: $0.id, name: $0.name), $0.name) })
        list("Look", "rectangle.3.group", ws.looks.items.map { (.look($0.id), $0.name) })
        Menu { command("Everything", .clearAll); ForEach(ClearTarget.all, id: \.layer) { t in command(t.title, .clear(t.layer)) }; if !ws.clearGroups.items.isEmpty { Divider(); ForEach(ws.clearGroups.items) { g in command(g.name, .clearGroup(g.id)) } } } label: { Label("Clear", systemImage: "xmark.circle") }
        Menu {
            if ws.timers.items.isEmpty { Text("No timers yet") }
            ForEach(ws.timers.items) { t in Menu(t.name) { command("Start", .timer(t.id, .start)); command("Stop", .timer(t.id, .stop)); command("Reset", .timer(t.id, .reset)) } }
        } label: { Label("Timer", systemImage: "timer") }
        Menu {
            if ws.props.items.isEmpty { Text("No props yet") }
            ForEach(ws.props.items) { p in Menu(p.name) { command("Show", .prop(p.id, on: true)); command("Hide", .prop(p.id, on: false)) } }
        } label: { Label("Prop", systemImage: "seal") }
        Menu {
            if ws.messages.items.isEmpty { Text("No messages yet") }
            ForEach(ws.messages.items) { m in Button(m.name) { add(m) } }
        } label: { Label("Message", systemImage: "text.bubble") }
        Menu {
            let screens = ws.screens.items.filter(\.isStage)
            if ws.stageLayouts.items.isEmpty { Text("No stage layouts yet") }
            else { ForEach(screens) { s in Menu(s.name) { ForEach(ws.stageLayouts.items) { l in command(l.name, .stageLayout(screen: s.id, layout: l.id)) } } } }
        } label: { Label("Stage layout", systemImage: "person.wave.2") }
    }
    private func command(_ t: String, _ c: Command) -> some View { Button(t) { model.add(c, ids) } }
    private func list(_ title: String, _ symbol: String, _ items: [(Command, String)]) -> some View {
        Menu { if items.isEmpty { Text("None yet") }; ForEach(items.indices, id: \.self) { i in command(items[i].1, items[i].0) } } label: { Label(title, systemImage: symbol) }
    }
    /// Placeholders the operator fills in; clocks and timers fill themselves.
    static func tokens(_ template: String) -> [String] {
        var seen: Set<String> = []
        return template.matches(of: #/\{([^{}]+)\}/#).map { String($0.1) }.filter { $0 != "clock" && !$0.hasPrefix("clock:") && !$0.hasPrefix("timer:") && seen.insert($0).inserted }
    }
    private func add(_ m: MessageSpec) {
        let t = Self.tokens(m.template)
        if t.isEmpty { model.add(.message(m.id, tokens: [:]), ids) }
        else { model.present(.fields(FieldsRequest(title: m.name, button: "Add", fields: t.map { ($0, "") }) { model.add(.message(m.id, tokens: $0), ids) })) }
    }
    private func chooseMedia() {
        let p = NSOpenPanel(); p.allowedContentTypes = [.image, .movie, .audio]; p.prompt = "Add"
        guard p.runModal() == .OK, let u = p.url, let m = MediaFiles.item(u) else { return }
        model.add([ProAction(media: m, size: MediaFiles.size(m) ?? model.options.slideSize)], ids)
    }
}

/// Layers that can be taken off air, with their keys.
struct ClearTarget {
    var layer: OutputLayer, title: String, symbol: String, key: Int?
    static let all: [ClearTarget] = [
        .init(layer: .slide, title: "Slide", symbol: "textformat", key: 2), .init(layer: .media, title: "Media", symbol: "photo", key: 3), .init(layer: .props, title: "Props", symbol: "seal", key: 4),
        .init(layer: .messages, title: "Messages", symbol: "text.bubble", key: 5), .init(layer: .announcements, title: "Announcements", symbol: "megaphone", key: 6), .init(layer: .audio, title: "Audio", symbol: "speaker.wave.2", key: 7),
        .init(layer: .videoInput, title: "Video input", symbol: "video", key: nil),
    ]
}
