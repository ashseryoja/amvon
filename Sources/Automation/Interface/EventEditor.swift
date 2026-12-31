import SwiftUI
import Core
import Render

/// The fields of one event: what runs and when.
struct EventEditor: View {
    let context: AppContext, scheduler: Scheduler
    @Binding var event: ScheduledEvent
    /// What it is called while it has no name of its own.
    let title: String

    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Field("Name") { NameField("Name", event.name, prompt: event.command == nil ? "Optional" : title, allowsEmpty: true) { event.name = $0 }.frame(maxWidth: 340) }
            Field("Action") { CommandField(context: context, command: $event.command).frame(maxWidth: 340) }
            Field("Repeat") { Segments(weekly, [.init(false, "Once"), .init(true, "By day of the week")]) }
            switch event.when {
            case .once(let d):
                Field("Date and time") { SecondsPicker(date: Binding(get: { d }, set: { event.when = .once($0) }), showsDay: true).fixedSize().dsField() }
            case .weekly(let days, let h, let m, let s):
                Field("Days") { HStack(spacing: DS.Space.xs) { ForEach(ordered, id: \.self) { w in
                    DayButton(day: w, isOn: days.contains(w)) { event.when = .weekly(days: days.symmetricDifference([w]), hour: h, minute: m, second: s) }
                } } }
                Field("Time") { SecondsPicker(date: Binding(get: { Calendar.current.date(bySettingHour: h, minute: m, second: s, of: Calendar.current.startOfDay(for: Date()).addingTimeInterval(43200)) ?? Date() }, set: { d in
                    let c = Calendar.current.dateComponents([.hour, .minute, .second], from: d); event.when = .weekly(days: days, hour: c.hour ?? 0, minute: c.minute ?? 0, second: c.second ?? 0)
                }), showsDay: false).fixedSize().dsField() }
            }
            HStack { Spacer(); Button("Run now") { if let c = event.command { context.commands.run(c) } }.buttonStyle(.ds(.outline)).disabled(event.command == nil).help("Runs this action once, right now, on air") }
        }.padding(DS.Space.xl)
    }
    private var ordered: [Int] { let f = Calendar.current.firstWeekday; return (0..<7).map { (f - 1 + $0) % 7 + 1 } }
    private var weekly: Binding<Bool> {
        Binding(get: { if case .weekly = event.when { true } else { false } }, set: { on in
            switch (event.when, on) {
            case (.once(let d), true): let c = Calendar.current.dateComponents([.weekday, .hour, .minute, .second], from: d); event.when = .weekly(days: [c.weekday ?? 1], hour: c.hour ?? 10, minute: c.minute ?? 0, second: c.second ?? 0)
            case (.weekly, false): event.when = .once(event.next(after: Date(), scheduler.calendar) ?? Date().addingTimeInterval(3600))
            default: break
            }
        })
    }
}
private struct DayButton: View {
    let day: Int, isOn: Bool, action: () -> Void
    var body: some View {
        Button(action: action) {
            Text(Calendar.current.shortWeekdaySymbols[day - 1]).font(DS.small).foregroundStyle(isOn ? .black : DS.ink2).frame(width: 42, height: 28).background(isOn ? .white : DS.raised, in: .capsule).contentShape(.rect)
        }.buttonStyle(.plain).help(Calendar.current.weekdaySymbols[day - 1]).accessibilityLabel(Calendar.current.weekdaySymbols[day - 1]).accessibilityAddTraits(isOn ? .isSelected : [])
    }
}
extension ScheduledEvent.When {
    /// “Weekdays, 18:00”.
    var words: String {
        switch self {
        case .once(let d): return d.formatted(date: .abbreviated, time: d.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 60) == 0 ? .shortened : .standard)
        case .weekly(let days, let h, let m, let s):
            let time = Calendar.current.date(from: DateComponents(year: 2001, month: 1, day: 1, hour: h, minute: m, second: s))!.formatted(date: .omitted, time: s == 0 ? .shortened : .standard), names = Calendar.current.shortWeekdaySymbols
            let which = days.count == 7 ? "Every day" : days.isEmpty ? "No days chosen" : days == [2, 3, 4, 5, 6] ? "Weekdays" : days.count == 1 ? "Every " + Calendar.current.weekdaySymbols[days.first! - 1] : days.sorted().map { names[$0 - 1] }.joined(separator: ", ")
            return "\(which), \(time)"
        }
    }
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
