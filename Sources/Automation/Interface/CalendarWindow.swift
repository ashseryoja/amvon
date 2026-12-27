import SwiftUI
import Core

struct CalendarWindow: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var scheduler: Scheduler
    @ObservedObject var store: Store<ScheduledEvent>
    @State private var selected: UUID?
    init(_ m: AutomationModel) { model = m; scheduler = m.scheduler; store = m.scheduler.store }

    var body: some View {
        HSplitView {
            VStack(spacing: 0) {
                List(selection: $selected) {
                    ForEach(store.items) { e in row(e).tag(e.id).contextMenu { Button("Duplicate") { duplicate(e) }; Button("Delete", role: .destructive) { delete(e.id) } } }
                        .onMove { store.items.move(fromOffsets: $0, toOffset: $1) }
                }.onDeleteCommand { if let selected { delete(selected) } }
                    .overlay { if store.items.isEmpty { ContentUnavailableView { Label("Nothing is scheduled", systemImage: "calendar.badge.clock") } description: { Text("Add an event to start a slide, macro or timer at a set time.") } actions: { Button("Add event", action: add) } } }
                Divider()
                HStack {
                    Button(action: add) { Label("Add event", systemImage: "plus") }.keyboardShortcut("n")
                    Spacer()
                    Picker("If late", selection: $scheduler.limit) {
                        Text("Skip late events").tag(10.0); Text("Run up to 1 minute late").tag(60.0); Text("Run up to 5 minutes late").tag(300.0); Text("Run up to 30 minutes late").tag(1800.0); Text("Run up to 2 hours late").tag(7200.0)
                    }.labelsHidden().fixedSize().help("What to do when this Mac was asleep or Amvon was closed at the time. A missed event runs once.")
                }.padding(10)
            }.frame(minWidth: 380, idealWidth: 460)
            VStack(alignment: .leading, spacing: 0) {
                if let i = store.items.firstIndex(where: { $0.id == selected }) { editor($store.items[i]) } else { ContentUnavailableView("Choose an event", systemImage: "calendar", description: Text("Its time and action appear here.")).frame(maxHeight: .infinity) }
                Divider()
                nextRuns.frame(height: 210)
            }.frame(minWidth: 420, maxWidth: .infinity)
        }.background(Color(red: 0.075, green: 0.086, blue: 0.11)).tint(.teal)
            .onAppear { if selected == nil { selected = store.items.first?.id } }
    }
    private func row(_ e: ScheduledEvent) -> some View {
        HStack(spacing: 10) {
            Toggle("On", isOn: Binding(get: { e.isOn }, set: { on in change(e.id) { $0.isOn = on; $0.since = Date() } })).toggleStyle(.switch).controlSize(.mini).labelsHidden().accessibilityLabel("\(name(e)) is on")
            VStack(alignment: .leading, spacing: 2) {
                Text(name(e)).lineLimit(1)
                Text(Self.when(e.when)).font(.callout).foregroundStyle(.secondary).lineLimit(1)
            }
            Spacer()
            if e.command == nil { Image(systemName: "exclamationmark.triangle").foregroundStyle(.orange).help("Choose an action for this event") }
            else if e.isOn, e.next(after: Date(), scheduler.calendar) == nil { Text("Past").font(.callout).foregroundStyle(.secondary) }
        }.padding(.vertical, 3).opacity(e.isOn ? 1 : 0.55)
    }
    private func name(_ e: ScheduledEvent) -> String { e.name.isEmpty ? e.command.map(model.text.title) ?? "New event" : e.name }

    static func when(_ w: ScheduledEvent.When) -> String {
        switch w {
        case .once(let d): return d.formatted(date: .abbreviated, time: d.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 60) == 0 ? .shortened : .standard)
        case .weekly(let days, let h, let m, let s):
            let time = Calendar.current.date(from: DateComponents(year: 2001, month: 1, day: 1, hour: h, minute: m, second: s))!.formatted(date: .omitted, time: s == 0 ? .shortened : .standard)
            let names = Calendar.current.shortWeekdaySymbols
            let which = days.count == 7 ? "Every day" : days.isEmpty ? "No days chosen" : days == [2, 3, 4, 5, 6] ? "Weekdays" : days.count == 1 ? "Every " + Calendar.current.weekdaySymbols[days.first! - 1] : days.sorted().map { names[$0 - 1] }.joined(separator: ", ")
            return "\(which), \(time)"
        }
    }
    @ViewBuilder private func editor(_ e: Binding<ScheduledEvent>) -> some View {
        Form {
            TextField("Name", text: e.name, prompt: Text(e.wrappedValue.command.map(model.text.title) ?? "Optional"))
            LabeledContent("Action") { HStack { CommandField(context: model.context, command: e.command); Button("Try now") { if let c = e.wrappedValue.command { model.context.commands.run(c) } }.disabled(e.wrappedValue.command == nil).help("Runs this action once, right now, on air") } }
            Picker("Repeat", selection: weekly(e)) { Text("Once").tag(false); Text("By day of the week").tag(true) }.pickerStyle(.segmented)
            switch e.wrappedValue.when {
            case .once(let d):
                LabeledContent("Date and time") { SecondsPicker(date: Binding(get: { d }, set: { v in e.wrappedValue.when = .once(v); e.wrappedValue.since = Date() }), showsDay: true).fixedSize() }
            case .weekly(let days, let h, let m, let s):
                LabeledContent("Days") { HStack(spacing: 4) { ForEach(ordered, id: \.self) { w in
                    let on = days.contains(w)
                    Button { var n = days; if on { n.remove(w) } else { n.insert(w) }; e.wrappedValue.when = .weekly(days: n, hour: h, minute: m, second: s); e.wrappedValue.since = Date() } label: { Text(Calendar.current.shortWeekdaySymbols[w - 1]).frame(width: 38, height: 26).background(on ? Color.teal.opacity(0.35) : Color.white.opacity(0.06), in: .rect(cornerRadius: 6)).contentShape(.rect) }
                        .buttonStyle(.plain).accessibilityLabel(Calendar.current.weekdaySymbols[w - 1]).accessibilityAddTraits(on ? .isSelected : [])
                } } }
                LabeledContent("Time") { SecondsPicker(date: Binding(get: { Calendar.current.date(bySettingHour: h, minute: m, second: s, of: Calendar.current.startOfDay(for: Date()).addingTimeInterval(43200)) ?? Date() }, set: { d in
                    let c = Calendar.current.dateComponents([.hour, .minute, .second], from: d)
                    e.wrappedValue.when = .weekly(days: days, hour: c.hour ?? 0, minute: c.minute ?? 0, second: c.second ?? 0); e.wrappedValue.since = Date()
                }), showsDay: false).fixedSize() }
            }
            HStack { Toggle("On", isOn: Binding(get: { e.wrappedValue.isOn }, set: { e.wrappedValue.isOn = $0; e.wrappedValue.since = Date() })); Spacer(); Button("Delete", role: .destructive) { delete(e.wrappedValue.id) } }
        }.formStyle(.grouped).scrollContentBackground(.hidden)
    }
    private var ordered: [Int] { let f = Calendar.current.firstWeekday; return (0..<7).map { (f - 1 + $0) % 7 + 1 } }
    private func weekly(_ e: Binding<ScheduledEvent>) -> Binding<Bool> {
        Binding(get: { if case .weekly = e.wrappedValue.when { true } else { false } }, set: { on in
            e.wrappedValue.since = Date()
            switch (e.wrappedValue.when, on) {
            case (.once(let d), true): let c = Calendar.current.dateComponents([.weekday, .hour, .minute, .second], from: d); e.wrappedValue.when = .weekly(days: [c.weekday ?? 1], hour: c.hour ?? 10, minute: c.minute ?? 0, second: c.second ?? 0)
            case (.weekly, false): e.wrappedValue.when = .once(e.wrappedValue.next(after: Date(), scheduler.calendar) ?? Date().addingTimeInterval(3600))
            default: break
            }
        })
    }
    private var nextRuns: some View {
        TimelineView(.everyMinute) { t in
            HStack(alignment: .top, spacing: 0) {
                VStack(alignment: .leading, spacing: 6) {
                    Text("Next").font(.headline)
                    let list = scheduler.upcoming(6, after: t.date)
                    if list.isEmpty { Text("Nothing is coming up").foregroundStyle(.secondary) }
                    ForEach(Array(list.enumerated()), id: \.offset) { _, r in HStack { Text(Self.day(r.date)).foregroundStyle(.secondary).frame(width: 130, alignment: .leading); Text(name(r.event)).lineLimit(1) }.font(.callout) }
                }.frame(maxWidth: .infinity, alignment: .leading).padding(14)
                Divider()
                VStack(alignment: .leading, spacing: 6) {
                    Text("Done").font(.headline)
                    if scheduler.log.isEmpty { Text("Nothing has run since Amvon opened").foregroundStyle(.secondary).font(.callout) }
                    ForEach(scheduler.log.prefix(6)) { l in HStack { Text(l.date.formatted(date: .omitted, time: .shortened)).foregroundStyle(.secondary); Text(l.text).foregroundStyle(l.ok ? Color.primary : .orange).lineLimit(1) }.font(.callout) }
                }.frame(maxWidth: .infinity, alignment: .leading).padding(14)
            }
        }
    }
    private static func day(_ d: Date) -> String {
        let t = d.formatted(date: .omitted, time: .shortened)
        return Calendar.current.isDateInToday(d) ? "Today, \(t)" : Calendar.current.isDateInTomorrow(d) ? "Tomorrow, \(t)" : d.formatted(.dateTime.weekday(.abbreviated).day().month(.abbreviated)) + ", " + t
    }
    private func change(_ id: UUID, _ f: (inout ScheduledEvent) -> Void) { if let i = store.items.firstIndex(where: { $0.id == id }) { f(&store.items[i]) } }
    private func add() {
        let next = Calendar.current.nextDate(after: Date(), matching: DateComponents(minute: 0), matchingPolicy: .nextTime) ?? Date().addingTimeInterval(3600)
        let e = ScheduledEvent(when: .once(next), command: nil); store.items.append(e); selected = e.id
    }
    private func duplicate(_ e: ScheduledEvent) { var n = e; n.id = UUID(); n.lastRun = nil; n.since = Date(); store.items.append(n); selected = n.id }
    private func delete(_ id: UUID) { let i = store.items.firstIndex { $0.id == id } ?? 0; store.items.removeAll { $0.id == id }; selected = store.items.indices.contains(i) ? store.items[i].id : store.items.last?.id }
}

/// SwiftUI's date field has no seconds on the Mac.
struct SecondsPicker: NSViewRepresentable {
    @Binding var date: Date
    let showsDay: Bool
    final class Target: NSObject { var set: (Date) -> Void = { _ in }; @objc func changed(_ p: NSDatePicker) { set(p.dateValue) } }
    func makeCoordinator() -> Target { Target() }
    func makeNSView(context: Context) -> NSDatePicker {
        let p = NSDatePicker(); p.datePickerStyle = .textFieldAndStepper; p.datePickerElements = showsDay ? [.yearMonthDay, .hourMinuteSecond] : .hourMinuteSecond
        p.target = context.coordinator; p.action = #selector(Target.changed); p.setAccessibilityLabel(showsDay ? "Date and time" : "Time"); return p
    }
    func updateNSView(_ p: NSDatePicker, context: Context) { context.coordinator.set = { date = $0 }; if p.dateValue != date { p.dateValue = date } }
}
