import SwiftUI
import Core
import Render
import ProFormat

/// Control from outside and over time: network, MIDI, OSC, calendar, timelines and timecode.
@MainActor public final class AutomationModule: FeatureModule {
    public static let title = "Automation"
    private(set) var model: AutomationModel?
    public init() {}
    public func activate(_ context: AppContext) {
        let m = AutomationModel(context); model = m
        let ui = context.ui
        ui.add(.window, id: "timeline", title: "Timeline", symbol: "timeline.selection", order: 60) { TimelineWindow(m) }
        ui.add(.window, id: "calendar", title: "Calendar", symbol: "calendar", order: 61) { CalendarWindow(m) }
        ui.add(.window, id: "timecode", title: "Timecode", symbol: "clock.badge.checkmark", order: 62) { TimecodeWindow(m) }
        ui.add(.settings, id: "network", title: "Network", symbol: "network", order: 70) { NetworkSettingsPage(model: m) }
        ui.add(.settings, id: "midi", title: "MIDI", symbol: "pianokeys", order: 71) { MIDISettingsPage(model: m, midi: m.midi) }
        ui.add(.settings, id: "osc", title: "OSC", symbol: "slider.horizontal.3", order: 72) { OSCSettingsPage(model: m, osc: m.osc) }
        ui.addMenu("Window", "Timeline", key: "t", modifiers: [.command, .option]) { ui.openWindow("timeline") }
        ui.addMenu("Window", "Calendar", key: "k", modifiers: [.command, .option]) { ui.openWindow("calendar") }
        ui.addMenu("Window", "Timecode", key: "j", modifiers: [.command, .option]) { ui.openWindow("timecode") }
    }
}
