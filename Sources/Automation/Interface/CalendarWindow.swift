import SwiftUI
import Core
import Render

struct CalendarWindow: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var scheduler: Scheduler
    @ObservedObject var store: Store<ScheduledEvent>
    @State private var selected: UUID?
    init(_ m: AutomationModel) { model = m; scheduler = m.scheduler; store = m.scheduler.store }

    var body: some View {
        Group {
            if store.items.isEmpty {
                EmptyState("calendar.badge.clock", "Nothing is scheduled", hint: "Start a slide, macro or timer at a set time.") { Button("Add event", action: add).buttonStyle(.ds(.primary)).keyboardShortcut("n") }
            } else {
                HStack(spacing: 0) {
                    list.frame(width: 340)
                    Hairline(vertical: true)
                    VStack(spacing: 0) {
                        ScrollView { if let i = store.items.firstIndex(where: { $0.id == selected }) { editor($store.items[i]) } }.frame(maxHeight: .infinity)
                        Hairline(); runs.frame(height: 210, alignment: .top)
                    }.frame(maxWidth: .infinity)
                }
            }
        }.toggleStyle(.ds).onAppear { if selected == nil { selected = store.items.first?.id } }
    }

    // MARK: List
    private var list: some View {
        VStack(spacing: 0) {
            ScrollView {
                LazyVStack(spacing: 2) {
                    ForEach(store.items) { e in
                        row(e).onTapGesture { selected = e.id }.accessibilityAddTraits(.isButton).accessibilityAction { selected = e.id }
                            .contextMenu {
                                Button("Move up") { shift(e.id, -1) }.disabled(store.items.first?.id == e.id); Button("Move down") { shift(e.id, 1) }.disabled(store.items.last?.id == e.id); Divider()
                                Button("Duplicate") { duplicate(e) }; Button("Delete", role: .destructive) { delete(e.id) }
                            }
                    }
                }.padding(DS.Space.m)
            }.listKeys(step: step) { if let selected { delete(selected) } }
            Hairline()
            HStack(spacing: DS.Space.xs) {
                IconButton("plus", "Add event", action: add).keyboardShortcut("n")
                IconButton("trash", "Delete") { if let selected { delete(selected) } }.disabled(selected == nil)
                Spacer()
                Choice("What to do with events missed while this Mac slept or Amvon was closed", $scheduler.limit, [(10, "Skip late events"), (60, "Run up to 1 minute late"), (300, "Run up to 5 minutes late"), (1800, "Run up to 30 minutes late"), (7200, "Run up to 2 hours late")], look: .pill)
            }.padding(DS.Space.m)
        }
    }
    private func row(_ e: ScheduledEvent) -> some View {
        HStack(spacing: DS.Space.m) {
            VStack(alignment: .leading, spacing: 2) {
                Text(name(e)).lineLimit(1)
                Text(Self.when(e.when)).font(DS.caption).foregroundStyle(DS.ink3).lineLimit(1)
            }.opacity(e.isOn ? 1 : 0.5)
            Spacer(minLength: 0)
            if e.command == nil { Image(systemName: "exclamationmark.triangle").foregroundStyle(DS.warn).help("Choose an action for this event").accessibilityLabel("No action chosen") }
            else if e.isOn, e.next(after: Date(), scheduler.calendar) == nil { Text("Past").font(DS.caption).foregroundStyle(DS.ink3) }
            Switch("\(name(e)) is on", Binding(get: { e.isOn }, set: { on in change(e.id) { $0.isOn = on; $0.since = Date() } }))
        }.padding(.vertical, DS.Space.m).dsRow(selected: e.id == selected)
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

    // MARK: Editor
    private func editor(_ e: Binding<ScheduledEvent>) -> some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Field("Name") { TextField("Name", text: e.name, prompt: placeholder(e.wrappedValue.command.map(model.text.title) ?? "Optional")).dsField().frame(maxWidth: 340) }
            Field("Action") { CommandField(context: model.context, command: e.command).frame(maxWidth: 340) }
            Field("Repeat") { Segments(weekly(e), [.init(false, "Once"), .init(true, "By day of the week")]) }
            switch e.wrappedValue.when {
            case .once(let d):
                Field("Date and time") { SecondsPicker(date: Binding(get: { d }, set: { v in e.wrappedValue.when = .once(v); e.wrappedValue.since = Date() }), showsDay: true).fixedSize().dsField() }
            case .weekly(let days, let h, let m, let s):
                Field("Days") { HStack(spacing: DS.Space.xs) { ForEach(ordered, id: \.self) { w in
                    let on = days.contains(w)
                    Button { var n = days; if on { n.remove(w) } else { n.insert(w) }; e.wrappedValue.when = .weekly(days: n, hour: h, minute: m, second: s); e.wrappedValue.since = Date() } label: {
                        Text(Calendar.current.shortWeekdaySymbols[w - 1]).font(DS.small).foregroundStyle(on ? .black : DS.ink2).frame(width: 42, height: 28).background(on ? .white : DS.raised, in: .capsule).contentShape(.rect)
                    }.buttonStyle(.plain).accessibilityLabel(Calendar.current.weekdaySymbols[w - 1]).accessibilityAddTraits(on ? .isSelected : [])
                } } }
                Field("Time") { SecondsPicker(date: Binding(get: { Calendar.current.date(bySettingHour: h, minute: m, second: s, of: Calendar.current.startOfDay(for: Date()).addingTimeInterval(43200)) ?? Date() }, set: { d in
                    let c = Calendar.current.dateComponents([.hour, .minute, .second], from: d)
                    e.wrappedValue.when = .weekly(days: days, hour: c.hour ?? 0, minute: c.minute ?? 0, second: c.second ?? 0); e.wrappedValue.since = Date()
                }), showsDay: false).fixedSize().dsField() }
            }
            HStack { Spacer(); Button("Run now") { if let c = e.wrappedValue.command { model.context.commands.run(c) } }.buttonStyle(.ds(.outline)).disabled(e.wrappedValue.command == nil).help("Runs this action once, right now, on air") }
        }.padding(DS.Space.xl)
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

    // MARK: What comes and what ran
    private var runs: some View {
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

    // MARK: Changes
    private func step(_ d: Int) {
        guard let i = store.items.firstIndex(where: { $0.id == selected }) else { selected = store.items.first?.id; return }
        if store.items.indices.contains(i + d) { selected = store.items[i + d].id }
    }
    private func shift(_ id: UUID, _ d: Int) { if let i = store.items.firstIndex(where: { $0.id == id }), store.items.indices.contains(i + d) { store.items.swapAt(i, i + d) } }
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
        let p = NSDatePicker(); p.datePickerStyle = .textField; p.datePickerElements = showsDay ? [.yearMonthDay, .hourMinuteSecond] : .hourMinuteSecond
        p.isBordered = false; p.isBezeled = false; p.drawsBackground = false; p.focusRingType = .none; p.font = .monospacedDigitSystemFont(ofSize: 13, weight: .regular); p.textColor = .white
        p.target = context.coordinator; p.action = #selector(Target.changed); p.setAccessibilityLabel(showsDay ? "Date and time" : "Time"); p.toolTip = "Type, or use the up and down arrows"; return p
    }
    func updateNSView(_ p: NSDatePicker, context: Context) { context.coordinator.set = { date = $0 }; if p.dateValue != date { p.dateValue = date } }
}
