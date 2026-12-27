import Foundation
import Core
import ProFormat

/// A picture format offered for NDI signals.
struct SignalFormat: Identifiable, Hashable {
    let title: String, width: Double, height: Double, rateN: Int, rateD: Int
    var id: String { title }
    var size: ProSize { ProSize(width, height) }
    static let rates: [(title: String, n: Int, d: Int)] = [("23.98", 24000, 1001), ("24", 24, 1), ("25", 25, 1), ("29.97", 30000, 1001), ("30", 30, 1), ("50", 50, 1), ("59.94", 60000, 1001), ("60", 60, 1)]
    static let all: [SignalFormat] = [("720p", 1280, 720, ["50", "59.94", "60"]), ("1080p", 1920, 1080, ["25", "29.97", "30", "50", "59.94", "60"]), ("4K", 3840, 2160, ["25", "30", "50", "60"])].flatMap { (n, w, h, r) in
        rates.filter { r.contains($0.title) }.map { SignalFormat(title: "\(n), \($0.title) fps", width: w, height: h, rateN: $0.n, rateD: $0.d) }
    }
    static let usual = all.first { $0.width == 1920 && $0.rateN == 60 && $0.rateD == 1 }!
    static func of(_ size: ProSize, _ s: NDISignal) -> SignalFormat? { all.first { $0.size == size && $0.rateN == s.rateN && $0.rateD == s.rateD } }
    static func rate(_ s: NDISignal) -> String { rates.first { $0.n == s.rateN && $0.d == s.rateD }?.title ?? s.rate.formatted(.number.precision(.fractionLength(0...2))) }
}

/// Where the picture of an output can go.
enum Destination { case display(DisplayInfo), ndi(SignalFormat, name: String), window, nowhere }

/// Which part of a display an output fills, for controllers that spread one signal over several walls.
enum DisplayPart: CaseIterable { case full, halves, quarters, thirds, own
    var title: String { switch self { case .full: "Whole display"; case .halves: "2 × 1"; case .quarters: "2 × 2"; case .thirds: "3 × 1"; case .own: "Own part" } }
    var grid: (columns: Int, rows: Int) { switch self { case .full, .own: (1, 1); case .halves: (2, 1); case .quarters: (2, 2); case .thirds: (3, 1) } }
    func cell(_ i: Int) -> ProRect { let g = grid, w = 1 / Double(g.columns), h = 1 / Double(g.rows); return ProRect(Double(i % g.columns) * w, Double(i / g.columns) * h, w, h) }
    static func of(_ f: ProRect) -> (part: DisplayPart, cell: Int) {
        for p in [DisplayPart.full, .halves, .quarters, .thirds] { for i in 0..<p.grid.columns * p.grid.rows { let c = p.cell(i); if abs(c.x - f.x) + abs(c.y - f.y) + abs(c.width - f.width) + abs(c.height - f.height) < 0.004 { return (p, i) } } }
        return (.own, 0)
    }
}

extension ProSize { var text: String { "\(Int(width.rounded())) × \(Int(height.rounded()))" } }

extension ScreenSpec {
    /// Gives an output its place. The screen takes the size of what it is shown on, so nothing is scaled on the way.
    mutating func send(_ output: Int, to d: Destination) {
        guard outputs.indices.contains(output) else { return }
        switch d {
        case .display(let i): outputs[output].assign(i); fit(output, to: i)
        case .ndi(let f, let name):
            outputs[output].kind = .ndi(name: name); outputs[output].displayUUID = nil
            var s = outputs[output].ndi ?? NDISignal(); s.rateN = f.rateN; s.rateD = f.rateD; outputs[output].ndi = s
            fill(f.size)
        case .window: outputs[output].kind = .window; outputs[output].displayUUID = nil
        case .nowhere: outputs[output].kind = .none; outputs[output].displayUUID = nil
        }
    }
    /// As large as the part of the display the output fills.
    mutating func fit(_ output: Int, to d: DisplayInfo) {
        let f = outputs[output].frame, one = ProSize((d.pixels.width * f.width).rounded(), (d.pixels.height * f.height).rounded())
        if one.width >= 16, one.height >= 16 { fill(one) }
    }
}
extension ScreensModel {
    /// Signals are told apart by their names alone, so each gets one of its own.
    func freeSignalName(_ base: String = "Amvon") -> String {
        free(base, context.workspace.screens.items.flatMap(\.outputs).compactMap { if case .ndi(let n) = $0.kind { n } else { nil } })
    }
    @discardableResult func addScreen(isStage: Bool, to d: Destination, arrangement: ScreenSpec.Arrangement = .single, size: ProSize? = nil) -> UUID {
        let id = addScreen(isStage: isStage), items = context.workspace.screens
        guard let i = items.items.firstIndex(where: { $0.id == id }) else { return id }
        var s = items.items[i]
        if case .ndi = d { s.name = free("NDI signal", items.items.map(\.name)) }
        if arrangement != .single { if arrangement == .mirror { s.outputs.append(OutputTarget()) }; s.rearrange(arrangement) }
        if let size { s.fill(size) }
        s.send(0, to: d); items.items[i] = s; screen = id
        return id
    }
}
