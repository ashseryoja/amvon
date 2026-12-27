import Foundation
import AppKit
import Combine
import Core
import ProFormat

enum TimerFormat: String, Codable, CaseIterable, Sendable {
    case automatic, hours, minutes, seconds, hoursMinutes, tenths
    var title: String {
        switch self {
        case .automatic: "5:00, hours when needed"; case .hours: "0:05:00"; case .minutes: "05:00, never hours"
        case .seconds: "300, seconds only"; case .hoursMinutes: "0:05, no seconds"; case .tenths: "5:00.0"
        }
    }
}

/// How a timer looks: kept beside `TimerSpec`, which only says what it counts.
struct TimerStyle: Codable, Hashable, Sendable {
    struct Warning: Codable, Hashable, Sendable { var seconds: Double; var color: ProColor }
    var format = TimerFormat.automatic
    /// The colour applies when this much time or less is left. The smallest matching one wins.
    var warnings: [Warning] = [Warning(seconds: 60, color: .timerWarning)]
    var overrunColor: ProColor? = .timerOverrun
    init() {}
    enum CodingKeys: String, CodingKey { case format, warnings, overrunColor }
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        format = (try? c.decode(TimerFormat.self, forKey: .format)) ?? .automatic
        warnings = try c.decodeIfPresent([Warning].self, forKey: .warnings) ?? []
        overrunColor = try c.decodeIfPresent(ProColor.self, forKey: .overrunColor)
    }
}
extension ProColor {
    static let timerWarning = ProColor(1, 0.80, 0.25), timerOverrun = ProColor(1, 0.52, 0.18)
}

struct MessageOptions: Codable, Hashable, Sendable {
    /// Values used last time, offered again and used when a macro or remote control names none.
    var values: [String: String] = [:]
    var startsTimers = false
}

struct StageNote: Codable, Hashable, Identifiable, Sendable { var text: String; var isPinned = false; var id: String { text } }

/// Everything this module remembers beyond the shared stores. Unknown or missing keys never make the file unreadable.
struct LiveToolsConfig: Codable, Equatable {
    struct Defaults: Codable, Equatable {
        var timerStyle = TimerStyle(), timerSeconds = 300.0, timerOverrun = false
        var messageAutoClear: Double?, messageTheme: ThemeReference?, messageStartsTimers = false
        var propTransition = Core.Transition(.dissolve, duration: 0.5), propAutoClear: Double?
        var stageFlashes = false, stageAutoClear: Double?
        init() {}
        enum CodingKeys: String, CodingKey { case timerStyle, timerSeconds, timerOverrun, messageAutoClear, messageTheme, messageStartsTimers, propTransition, propAutoClear, stageFlashes, stageAutoClear }
        init(from d: Decoder) throws {
            let c = try d.container(keyedBy: CodingKeys.self)
            func v<T: Decodable>(_ k: CodingKeys, _ fallback: T) throws -> T { try c.decodeIfPresent(T.self, forKey: k) ?? fallback }
            timerStyle = try v(.timerStyle, timerStyle); timerSeconds = try v(.timerSeconds, timerSeconds); timerOverrun = try v(.timerOverrun, false)
            messageAutoClear = try c.decodeIfPresent(Double.self, forKey: .messageAutoClear); messageTheme = try c.decodeIfPresent(ThemeReference.self, forKey: .messageTheme)
            messageStartsTimers = try v(.messageStartsTimers, false)
            propTransition = try v(.propTransition, propTransition); propAutoClear = try c.decodeIfPresent(Double.self, forKey: .propAutoClear)
            stageFlashes = try v(.stageFlashes, false); stageAutoClear = try c.decodeIfPresent(Double.self, forKey: .stageAutoClear)
        }
    }
    var defaults = Defaults()
    var timerStyles: [String: TimerStyle] = [:]
    var messageOptions: [String: MessageOptions] = [:]
    var macroShortcuts: [String: KeyShortcut] = [:]
    var clearShortcuts: [String: KeyShortcut] = [:]
    var clearColors: [String: ProColor] = [:]
    /// Collections in the user's order, including empty ones.
    var propCollections: [String] = [], macroCollections: [String] = []
    var stageNotes: [StageNote] = []
    var onePropAtATime = false, macrosAsList = false

    init() {}
    enum CodingKeys: String, CodingKey { case defaults, timerStyles, messageOptions, macroShortcuts, clearShortcuts, clearColors, propCollections, macroCollections, stageNotes, onePropAtATime, macrosAsList }
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        func v<T: Decodable>(_ k: CodingKeys, _ fallback: T) throws -> T { try c.decodeIfPresent(T.self, forKey: k) ?? fallback }
        defaults = try v(.defaults, Defaults()); timerStyles = try v(.timerStyles, [:]); messageOptions = try v(.messageOptions, [:])
        macroShortcuts = try v(.macroShortcuts, [:]); clearShortcuts = try v(.clearShortcuts, [:]); clearColors = try v(.clearColors, [:])
        propCollections = try v(.propCollections, []); macroCollections = try v(.macroCollections, []); stageNotes = try v(.stageNotes, [])
        onePropAtATime = try v(.onePropAtATime, false); macrosAsList = try v(.macrosAsList, false)
    }
}

/// `Settings/live-tools.json` in the workspace.
@MainActor final class LiveToolsSettings: ObservableObject {
    private let store: Store<LiveToolsConfig>
    private var bag: Set<AnyCancellable> = []
    init(_ workspace: Workspace) {
        store = Store(workspace.root.appendingPathComponent("Settings/live-tools.json"), defaults: [LiveToolsConfig()])
        store.objectWillChange.sink { [weak self] in self?.objectWillChange.send() }.store(in: &bag)
        NotificationCenter.default.publisher(for: NSApplication.willTerminateNotification).sink { [store] _ in MainActor.assumeIsolated { store.save() } }.store(in: &bag)
    }
    var config: LiveToolsConfig {
        get { store.items.first ?? LiveToolsConfig() }
        set { if newValue != store.items.first { store.items = [newValue] } }
    }
    func save() { store.save() }

    func style(_ timer: UUID) -> TimerStyle { config.timerStyles[timer.uuidString] ?? config.defaults.timerStyle }
    func setStyle(_ s: TimerStyle, for timer: UUID) { config.timerStyles[timer.uuidString] = s }
    func options(_ message: UUID) -> MessageOptions { config.messageOptions[message.uuidString] ?? MessageOptions(startsTimers: config.defaults.messageStartsTimers) }
    func setOptions(_ o: MessageOptions, for message: UUID) { config.messageOptions[message.uuidString] = o }
}
