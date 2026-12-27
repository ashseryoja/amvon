import Foundation
import Core

/// Things that went wrong during a show and would otherwise pass unnoticed. Each is reported once.
@MainActor final class Problems: ObservableObject {
    struct Problem: Identifiable, Equatable {
        var id: String, title: String, detail: String
        /// Set for macros a song asks for and nobody has, so one can be made in place.
        var macroID: String?, macroName: String?
        static func missing(_ what: String, _ id: String) -> Problem {
            Problem(id: "\(what)/\(id)", title: "A \(what) is missing", detail: "Something asked for a \(what) that was deleted.")
        }
        static func missingMacro(_ id: String, _ name: String) -> Problem {
            Problem(id: "macro/\(id.uppercased())/\(name)", title: name.isEmpty ? "A macro is missing" : "Macro “\(name)” is missing", detail: "A slide or a control asked for it and nothing happened. Create it, or import it with your other macros.", macroID: id, macroName: name)
        }
    }
    @Published private(set) var items: [Problem] = []
    private var reported: Set<String> = []

    func report(_ p: Problem) {
        guard reported.insert(p.id).inserted else { return }
        items.append(p)
        NSLog("Amvon: %@. %@", p.title, p.detail)
    }
    /// Stays reported, so it does not come back during this show.
    func dismiss(_ id: String) { items.removeAll { $0.id == id } }
    func dismissAll() { items = [] }
    /// Forgets missing macros that have turned up since; should they vanish again, that is news again.
    func recheck(_ macros: [MacroSpec]) {
        for p in items { if let id = p.macroID, MacroLookup.find(id: id, name: p.macroName ?? "", in: macros) != nil { dismiss(p.id); reported.remove(p.id) } }
    }
}
