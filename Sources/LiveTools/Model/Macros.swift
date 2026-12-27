import Foundation
import Core

enum MacroLookup {
    /// Songs carry both an identifier and a name. The identifier decides; after moving between computers only the name may match.
    static func find(id: String, name: String, in macros: [MacroSpec]) -> MacroSpec? {
        if !id.isEmpty, let m = macros.first(where: { $0.id.caseInsensitiveCompare(id) == .orderedSame }) { return m }
        guard !name.isEmpty else { return nil }
        if let m = macros.first(where: { $0.name == name }) { return m }
        func plain(_ s: String) -> String { s.trimmingCharacters(in: .whitespacesAndNewlines).folding(options: [.caseInsensitive, .widthInsensitive], locale: nil) }
        let wanted = plain(name)
        return wanted.isEmpty ? nil : macros.first { plain($0.name) == wanted }
    }
    /// Macros `id` would start, directly or through others, that lead back to it.
    static func loops(_ id: String, in macros: [MacroSpec]) -> Bool {
        var seen: Set<String> = [], queue = [id]
        while let next = queue.popLast() {
            guard let m = find(id: next, name: "", in: macros) else { continue }
            for case .macro(let i, let n) in m.commands {
                guard let t = find(id: i, name: n, in: macros) else { continue }
                if t.id.caseInsensitiveCompare(id) == .orderedSame { return true }
                if seen.insert(t.id).inserted { queue.append(t.id) }
            }
        }
        return false
    }
}

@MainActor final class MacroRunner: ObservableObject {
    static let limit = 500
    let context: AppContext, problems: Problems
    @Published private(set) var lastRun: (id: String, stamp: UUID)?
    private var running: [String] = [], budget = 0
    init(_ context: AppContext, problems: Problems) { self.context = context; self.problems = problems }

    /// Runs the commands in order. False when there is no such macro.
    func run(id: String, name: String) -> Bool {
        guard let m = MacroLookup.find(id: id, name: name, in: context.workspace.macros.items) else { problems.report(.missingMacro(id, name)); return false }
        // The macro may come back through another macro or through a slide it shows.
        guard !running.contains(m.id) else {
            let chain = running.compactMap { id in context.workspace.macros.items.first { $0.id == id }?.name } + [m.name]
            problems.report(.init(id: "loop/\(m.id)", title: "Macro “\(m.name)” starts itself", detail: "The repeat was skipped: \(chain.joined(separator: " → "))."))
            return true
        }
        if running.isEmpty { budget = Self.limit; lastRun = (m.id, UUID()) }
        running.append(m.id); defer { running.removeLast() }
        for (i, c) in m.commands.enumerated() {
            guard budget > 0 else {
                problems.report(.init(id: "limit/\(running[0])", title: "Macro “\(m.name)” was stopped", detail: "It ran more than \(Self.limit) commands through other macros."))
                return true
            }
            budget -= 1
            if let why = c.problem(context), !c.isMacro { report(m, i, why); continue }
            if !context.commands.run(c), c.failureMatters { report(m, i, c.failureText) }
        }
        return true
    }
    private func report(_ m: MacroSpec, _ i: Int, _ why: String) {
        problems.report(.init(id: "command/\(m.id)/\(i)/\(why)", title: "Macro “\(m.name)” could not do everything", detail: "Step \(i + 1) (\(m.commands[i].kind.title.lowercased())): \(why)"))
    }
}
