import SwiftUI
import Core
import Render

extension ScheduledEvent: NamedItem {}

/// Everything that runs by itself at a set time: the events on the left, the chosen one on the right, below it what comes next and what ran.
struct CalendarWindow: View {
    let model: AutomationModel
    @ObservedObject var scheduler: Scheduler
    @ObservedObject var store: Store<ScheduledEvent>
    @State private var chosen: UUID?
    @State private var keys = ListKeys()
    init(_ m: AutomationModel) { model = m; scheduler = m.scheduler; store = m.scheduler.store }
    private var events: EditedList<ScheduledEvent> { model.events }
    private var selected: ScheduledEvent? { events[chosen] ?? store.items.first }

    var body: some View {
        Group {
            if store.items.isEmpty {
                EmptyState("calendar.badge.clock", "Nothing is scheduled", hint: "Start a slide, macro or timer at a set time.") { Button("Add event", action: add).buttonStyle(.ds(.primary)).keyboardShortcut("n") }
            } else {
                HStack(spacing: 0) {
                    list.frame(width: 340)
                    Hairline(vertical: true)
                    VStack(spacing: 0) {
                        ScrollView { if let e = selected { EventEditor(context: model.context, scheduler: scheduler, event: events.binding(e), title: name(e)).id(e.id) } }.frame(maxHeight: .infinity)
                        Hairline(); EventRuns(scheduler: scheduler, name: name).frame(height: 210, alignment: .top)
                    }.frame(maxWidth: .infinity)
                }
            }
        }.toggleStyle(.ds).background(WindowUndo { [undo = events.undo] in undo.lists })
    }
    private var list: some View {
        VStack(spacing: 0) {
            ScrollViewReader { scroll in
                ScrollView {
                    LazyVStack(spacing: 2) {
                        ItemRows(events, duplicate: duplicate, delete: delete) { e in
                            EventRow(event: e, name: name(e), isSelected: e.id == selected?.id, calendar: scheduler.calendar) { on in events.change(e.id) { $0.isOn = on } }
                                .onTapGesture { chosen = e.id; keys.take() }.accessibilityElement(children: .contain).accessibilityAddTraits(e.id == selected?.id ? [.isButton, .isSelected] : .isButton).accessibilityAction { chosen = e.id }
                        }
                    }.padding(DS.Space.m)
                }.onChange(of: chosen) { if let chosen { scroll.scrollTo(chosen) } }
            }.listKeys(keys, in: store.items.map(\.id), chosen: selected?.id, choose: { chosen = $0 }, delete: { events[$0].map(delete) })
            Hairline()
            HStack(spacing: DS.Space.xs) {
                IconButton("plus", "Add event (⌘N)", action: add).keyboardShortcut("n")
                IconButton("trash", "Delete") { selected.map(delete) }
                Spacer()
                Choice("What to do with events missed while this Mac slept or Amvon was closed", $scheduler.limit, [(10, "Skip late events"), (60, "Run up to 1 minute late"), (300, "Run up to 5 minutes late"), (1800, "Run up to 30 minutes late"), (7200, "Run up to 2 hours late")], look: .pill)
            }.padding(DS.Space.m)
        }
    }
    private func name(_ e: ScheduledEvent) -> String { e.name.isEmpty ? e.command?.title(in: model.context) ?? "New event" : e.name }

    private func add() {
        let next = Calendar.current.nextDate(after: Date(), matching: DateComponents(minute: 0), matchingPolicy: .nextTime) ?? Date().addingTimeInterval(3600)
        chosen = events.add(ScheduledEvent(when: .once(next), command: nil), after: selected?.id)
    }
    private func duplicate(_ id: UUID) { if let n = events.duplicate(id, { $0.lastRun = nil; $0.since = Date() }) { chosen = n } }
    private func delete(_ e: ScheduledEvent) {
        if e.id == selected?.id { chosen = store.items.map(\.id).neighbour(of: e.id) }
        events.delete(e.id); model.context.postUndoable("Deleted “\(name(e))”.", by: events.undo)
    }
}
private struct EventRow: View {
    let event: ScheduledEvent, name: String, isSelected: Bool, calendar: Calendar, turn: (Bool) -> Void
    var body: some View {
        HStack(spacing: DS.Space.m) {
            VStack(alignment: .leading, spacing: 2) {
                Text(name).lineLimit(1)
                Text(event.when.words).font(DS.caption).foregroundStyle(DS.ink3).lineLimit(1)
            }.opacity(event.isOn ? 1 : 0.5).help("\(name)\n\(event.when.words)")
            Spacer(minLength: 0)
            if event.command == nil { Image(systemName: "exclamationmark.triangle").foregroundStyle(DS.warn).help("Choose an action for this event").accessibilityLabel("No action chosen") }
            else if event.isOn, event.next(after: Date(), calendar) == nil { Text("Past").font(DS.caption).foregroundStyle(DS.ink3) }
            Switch("\(name) is on", Binding(get: { event.isOn }, set: turn))
        }.padding(.vertical, DS.Space.m).dsRow(selected: isSelected)
    }
}

/// What comes next and what ran.
private struct EventRuns: View {
    @ObservedObject var scheduler: Scheduler
    let name: (ScheduledEvent) -> String
    var body: some View {
        TimelineView(.everyMinute) { t in
            HStack(alignment: .top, spacing: DS.Space.xxl) {
                VStack(alignment: .leading, spacing: DS.Space.s) {
                    SectionLabel("Next")
                    let list = scheduler.upcoming(6, after: t.date)
                    if list.isEmpty { Text("Nothing is coming up").font(DS.small).foregroundStyle(DS.ink3) }
                    ForEach(Array(list.enumerated()), id: \.offset) { _, r in line(Self.day(r.date), 132, name(r.event)) }
                }.frame(maxWidth: .infinity, alignment: .leading)
                VStack(alignment: .leading, spacing: DS.Space.s) {
                    SectionLabel("Done")
                    if scheduler.log.isEmpty { Text("Nothing yet").font(DS.small).foregroundStyle(DS.ink3) }
                    ForEach(scheduler.log.prefix(6)) { l in line(l.date.formatted(date: .omitted, time: .shortened), 52, l.text, problem: !l.ok) }
                }.frame(width: 200, alignment: .leading)
            }.padding(DS.Space.xl)
        }
    }
    private func line(_ time: String, _ width: Double, _ text: String, problem: Bool = false) -> some View {
        HStack(spacing: DS.Space.m) { Text(time).foregroundStyle(DS.ink3).monospacedDigit().frame(width: width, alignment: .leading); Text(text).foregroundStyle(problem ? DS.bad : DS.ink2) }.font(DS.small).lineLimit(1).help(text)
    }
    private static func day(_ d: Date) -> String {
        let t = d.formatted(date: .omitted, time: .shortened)
        return Calendar.current.isDateInToday(d) ? "Today, \(t)" : Calendar.current.isDateInTomorrow(d) ? "Tomorrow, \(t)" : d.formatted(.dateTime.weekday(.abbreviated).day().month(.abbreviated)) + ", " + t
    }
}
