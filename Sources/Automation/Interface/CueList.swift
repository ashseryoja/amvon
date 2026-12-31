import SwiftUI
import Core
import Render

/// The cues of a timeline as a list. A click chooses a cue; a double click, Return or the arrow beside it opens what it does.
struct CueList: View {
    let context: AppContext
    @ObservedObject var player: TimelinePlayer
    let timeline: Timeline, keys: ListKeys
    @Binding var choice: CueChoice
    @State private var editing: UUID?

    var body: some View {
        let ids = timeline.cues.map(\.id)
        VStack(spacing: 0) {
            ScrollViewReader { scroll in
                ScrollView { LazyVStack(spacing: 2) { ForEach(timeline.cues) { row($0, ids) } }.padding(DS.Space.m) }
                    .listKeys(keys) { k, extends in
                        switch k {
                        case .up: choice.step(-1, extends: extends, in: ids)
                        case .down: choice.step(1, extends: extends, in: ids)
                        case .all: choice.chooseAll(ids)
                        case .open: editing = choice.shown
                        case .delete: delete()
                        case .leave: choice.clear()
                        case .left, .right: break
                        }
                    }.onChange(of: choice.shown) { if let c = choice.shown { scroll.scrollTo(c) } }
            }.overlay { if ids.isEmpty { EmptyState("record.circle", "No cues yet", hint: "Press Record, then Play, and run the show.") } }
            Hairline()
            HStack(spacing: DS.Space.xs) {
                AddCue(context: context, player: player, head: player.head)
                IconButton("trash", "Delete", action: delete).disabled(choice.isEmpty)
                Spacer()
                Text(choice.count > 1 ? "\(choice.count) of \(ids.count) chosen" : ids.count == 1 ? "1 cue" : "\(ids.count) cues").font(DS.small).foregroundStyle(DS.ink3).padding(.trailing, DS.Space.m)
            }.padding(DS.Space.m)
        }
    }
    private func row(_ c: TimelineCue, _ all: [UUID]) -> some View {
        let words = player.title(c)
        return HStack(spacing: DS.Space.m) {
            ValueField("Time", Binding(get: { c.time }, set: { t in player.change(c.id, "Change time", as: "time") { $0.time = t } }), help: "Time: 75.5, 1:15.5 or 1:02:03", width: 92, step: { max(0, $0 + $1 * 0.1) }, text: TimeText.write, parse: TimeText.read)
            Image(systemName: c.command.symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 18)
            Text(words).lineLimit(1).truncationMode(.middle).help(words)
            Spacer(minLength: 0)
            IconButton("chevron.down", "Choose another action (Return)", size: 26) { choice.choose(c.id); editing = c.id }
                .popover(isPresented: Binding(get: { editing == c.id }, set: { if !$0, editing == c.id { editing = nil } }), arrowEdge: .bottom) {
                    CommandPicker(context: context) { new in player.change(c.id, "Change action") { $0.command = new; $0.position = nil }; editing = nil }.onDisappear { keys.take() }
                }
        }.dsRow(selected: choice.contains(c.id)).accessibilityElement(children: .contain).accessibilityAddTraits(choice.contains(c.id) ? .isSelected : [])
            .onTapGesture { if NSApp.currentEvent?.clickCount == 2 { editing = c.id } else { choice.click(c.id, in: all); keys.take() } }
            .contextMenu { Button("Change action…") { choice.choose(c.id); editing = c.id }; CueMenu(player: player, cue: c, choice: $choice) }.id(c.id)
    }
    private func delete() {
        guard !choice.isEmpty else { return }
        let all = timeline.cues.map(\.id), ids = choice.ids, next = all.last { ids.contains($0) }.flatMap(all.firstIndex(of:)).flatMap { i in all[i...].first { !ids.contains($0) } ?? all[..<i].last { !ids.contains($0) } }
        choice.clear(); if let next { choice.choose(next) }; player.delete(ids)
    }
}
/// Adds something at the time shown, which is the time this was opened, even while the timeline plays on.
private struct AddCue: View {
    let context: AppContext, player: TimelinePlayer
    @ObservedObject var head: Playhead
    @State private var time: Double?
    var body: some View {
        Button { time = head.position } label: { Label("Add cue at \(TimeText.write(time ?? head.position))", systemImage: "plus").monospacedDigit() }.buttonStyle(.ds())
            .popover(isPresented: Binding(get: { time != nil }, set: { if !$0 { time = nil } }), arrowEdge: .top) { CommandPicker(context: context) { c in if let time { player.add(c, at: time) }; time = nil } }
    }
}
