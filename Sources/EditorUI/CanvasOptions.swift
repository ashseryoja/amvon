import Combine
import Foundation

/// What helps on the canvas, the same for every slide. Remembered between launches.
@MainActor final class CanvasOptions: ObservableObject {
    static let shared = CanvasOptions(.standard)
    private let store: UserDefaults
    @Published var showsGrid: Bool { didSet { store.set(showsGrid, forKey: "editor.grid") } }
    /// Distance of grid lines in slide units.
    @Published var gridStep: Double { didSet { store.set(gridStep, forKey: "editor.gridStep") } }
    @Published var snaps: Bool { didSet { store.set(snaps, forKey: "editor.snaps") } }
    @Published var showsRulers: Bool { didSet { store.set(showsRulers, forKey: "editor.rulers") } }
    @Published var showsGuides: Bool { didSet { store.set(showsGuides, forKey: "editor.guides") } }
    init(_ d: UserDefaults) {
        store = d
        func on(_ k: String, _ v: Bool) -> Bool { d.object(forKey: "editor." + k) as? Bool ?? v }
        showsGrid = on("grid", false); snaps = on("snaps", true); showsRulers = on("rulers", true); showsGuides = on("guides", true)
        let g = d.double(forKey: "editor.gridStep"); gridStep = g >= 2 ? g : 60
    }
}
