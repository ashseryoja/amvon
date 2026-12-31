import Foundation
import AppKit
import Combine
import SwiftUI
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

/// Everything this module remembers beyond the shared stores. Unknown or missing keys never make the file unreadable.
struct LiveToolsConfig: Codable, Equatable {
    struct Defaults: Codable, Equatable {
        var timerStyle = TimerStyle(), timerSeconds = 300.0, timerOverrun = false
        var propTransition = Core.Transition(.dissolve, duration: 0.5), propAutoClear: Double?
        init() {}
        enum CodingKeys: String, CodingKey { case timerStyle, timerSeconds, timerOverrun, propTransition, propAutoClear }
        init(from d: Decoder) throws {
            let c = try d.container(keyedBy: CodingKeys.self)
            func v<T: Decodable>(_ k: CodingKeys, _ fallback: T) throws -> T { try c.decodeIfPresent(T.self, forKey: k) ?? fallback }
            timerStyle = try v(.timerStyle, timerStyle); timerSeconds = try v(.timerSeconds, timerSeconds); timerOverrun = try v(.timerOverrun, false)
            propTransition = try v(.propTransition, propTransition); propAutoClear = try c.decodeIfPresent(Double.self, forKey: .propAutoClear)
        }
    }
    var defaults = Defaults()
    /// On the screen, for every timer. The format and colours beside it are `defaults.timerStyle`.
    var timerLook = TimerLook()
    /// Timers with a format and colours of their own.
    var timerStyles: [String: TimerStyle] = [:]
    var macroShortcuts: [String: KeyShortcut] = [:]
    /// Collections in the user's order, including empty ones.
    var propCollections: [String] = [], macroCollections: [String] = []
    var onePropAtATime = false, macrosAsList = false

    init() {}
    enum CodingKeys: String, CodingKey { case defaults, timerLook, timerStyles, macroShortcuts, propCollections, macroCollections, onePropAtATime, macrosAsList }
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        func v<T: Decodable>(_ k: CodingKeys, _ fallback: T) throws -> T { try c.decodeIfPresent(T.self, forKey: k) ?? fallback }
        defaults = try v(.defaults, Defaults()); timerLook = try v(.timerLook, TimerLook()); timerStyles = try v(.timerStyles, [:])
        macroShortcuts = try v(.macroShortcuts, [:])
        propCollections = try v(.propCollections, []); macroCollections = try v(.macroCollections, [])
        onePropAtATime = try v(.onePropAtATime, false); macrosAsList = try v(.macrosAsList, false)
    }
}

/// `Settings/live-tools.json` in the workspace.
@MainActor final class LiveToolsSettings: ObservableObject {
    private let store: Store<LiveToolsConfig>
    private let undo: UndoHub
    private var bag: Set<AnyCancellable> = []
    init(_ workspace: Workspace, undo: UndoHub) {
        self.undo = undo
        store = workspace.list("live-tools", defaults: [LiveToolsConfig()])
        store.objectWillChange.sink { [weak self] in self?.objectWillChange.send() }.store(in: &bag)
    }
    var config: LiveToolsConfig {
        get { store.items.first ?? LiveToolsConfig() }
        set { if newValue != store.items.first { store.items = [newValue] } }
    }
    func save() { store.save() }
    /// Changes one of them so that ⌘Z takes it back; `key` as in `Store.edit`.
    func edit<T: Equatable>(_ name: String, _ path: WritableKeyPath<LiveToolsConfig, T>, as key: String? = nil, to new: T) {
        undo.change(name, as: key.map { "live-tools/\($0)" }, from: config[keyPath: path], to: new) { [weak self] in self?.config[keyPath: path] = $0 }
    }
    /// The same for the fields of an editor.
    func binding<T: Equatable>(_ path: WritableKeyPath<LiveToolsConfig, T>, _ name: String) -> Binding<T> { Binding { self.config[keyPath: path] } set: { self.edit(name, path, as: "\(path.hashValue)", to: $0) } }

    func style(_ timer: UUID) -> TimerStyle { config.timerStyles[timer.uuidString] ?? config.defaults.timerStyle }
    func setStyle(_ s: TimerStyle?, for timer: UUID) { edit("Change timer", \.timerStyles[timer.uuidString], as: timer.uuidString, to: s) }
}
