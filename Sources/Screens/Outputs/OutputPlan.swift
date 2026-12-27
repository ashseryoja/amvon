import CoreGraphics
import Foundation
import Core
import ProFormat

/// Which output windows should exist right now, worked out from the screens, the connected displays and what is switched on.
/// It has no side effects, so plugging, unplugging and every arrangement can be tested without a display.
struct OutputPlan: Equatable {
    struct Key: Hashable { var screen: UUID; var output: Int }
    enum Place: Equatable { case display(DisplayInfo, frame: CGRect), window, ndi
        /// Moving to another place of the same sort keeps the window.
        func isSameSort(as o: Place) -> Bool { switch (self, o) { case (.display, .display), (.window, .window), (.ndi, .ndi): true; default: false } }
    }
    /// Parts of an output's width that overlap its neighbours.
    struct Blend: Equatable { var left = 0.0, right = 0.0 }
    struct Item: Equatable, Identifiable {
        var key: Key, place: Place, title: String, isStage: Bool
        /// The part of the screen shown here, as fractions from the top left.
        var region: CGRect
        /// Size of the whole screen in its own units.
        var size: ProSize
        var blend = Blend(), target: OutputTarget
        var id: Key { key }
        /// Width to height of what this output shows.
        var aspect: Double { max(0.01, size.width * region.width) / max(0.01, size.height * region.height) }
    }
    struct Problem: Equatable, Identifiable {
        enum Kind: Equatable { case disconnected(String), coversOperator(DisplayInfo), needsNDI, needsSDK(String), notAssigned, taken(String), sameName(String) }
        var key: Key, screen: String, kind: Kind
        var id: Key { key }
        var text: String {
            switch kind {
            case .disconnected(let n): "“\(n)” is not connected. “\(screen)” comes back by itself when it is."
            case .coversOperator(let d): "You work on “\(d.name)”. Amvon asks before “\(screen)” covers it."
            case .needsNDI: "“\(screen)” is an NDI signal. This Mac has no NDI library yet: it comes with the free NDI Tools."
            case .sameName(let n): "“\(screen)” and “\(n)” have the same NDI name. Give one of them another."
            case .needsSDK(let n): "“\(screen)” is set to \(n), which Amvon cannot send yet."
            case .notAssigned: "“\(screen)” has no output yet."
            case .taken(let n): "“\(screen)” and “\(n)” use the same part of one display."
            }
        }
    }
    var items: [Item] = [], problems: [Problem] = []

    /// `occupied`: displays with one of the operator's windows. `allowed`: those the operator agreed to cover.
    static func make(_ screens: [ScreenSpec], displays: [DisplayInfo], audience: Bool, stage: Bool, occupied: Set<UInt32> = [], allowed: Set<UInt32> = [], ndi: Bool = NDILibrary.isInstalled) -> OutputPlan {
        var plan = OutputPlan()
        for s in screens where s.isStage ? stage : audience {
            for (i, region, blend) in s.regions {
                let t = s.outputs[i], key = Key(screen: s.id, output: i), title = s.regions.count > 1 ? "\(s.name) \(i + 1)" : s.name
                var item = Item(key: key, place: .window, title: title, isStage: s.isStage, region: region, size: s.size, blend: blend, target: t)
                func fail(_ k: Problem.Kind) { plan.problems.append(Problem(key: key, screen: title, kind: k)) }
                switch t.kind {
                case .none: fail(.notAssigned)
                case .ndi(let name):
                    guard ndi else { fail(.needsNDI); continue }
                    // One Mac cannot send two signals of one name.
                    if let other = plan.items.first(where: { if case .ndi(let n) = $0.target.kind { n == name } else { false } }) { fail(.sameName(other.title)); continue }
                    item.place = .ndi; plan.items.append(item)
                case .syphon: fail(.needsSDK("Syphon"))
                case .window: plan.items.append(item)
                case .display(_, let name):
                    guard let d = t.display(in: displays) else { fail(.disconnected(name)); continue }
                    guard !occupied.contains(d.id) || allowed.contains(d.id) else { fail(.coversOperator(d)); continue }
                    let f = t.area(on: d.frame)
                    if let other = plan.items.first(where: { if case .display(let o, let g) = $0.place { o.id == d.id && g == f } else { false } }) { fail(.taken(other.title)) }
                    item.place = .display(d, frame: f)
                    plan.items.append(item)
                }
            }
        }
        return plan
    }
}

extension OutputTarget {
    /// The part of a display used by this output. `frame` counts from the top left, windows from the bottom left.
    func area(on d: CGRect) -> CGRect {
        let w = min(max(frame.width, 0.02), 1), h = min(max(frame.height, 0.02), 1), x = min(max(frame.x, 0), 1 - w), y = min(max(frame.y, 0), 1 - h)
        return CGRect(x: d.minX + x * d.width, y: d.maxY - (y + h) * d.height, width: w * d.width, height: h * d.height).integral
    }
}
extension ScreenSpec {
    /// How many outputs the arrangement uses.
    var outputCount: Int {
        switch arrangement { case .single: 1; case .mirror: max(1, outputs.count); case .grid(let r, let c): max(1, r) * max(1, c); case .edgeBlend: max(2, outputs.count) }
    }
    /// Each output in use, the part of the screen it shows, and its overlap with the neighbours.
    var regions: [(index: Int, region: CGRect, blend: OutputPlan.Blend)] {
        let all = CGRect(x: 0, y: 0, width: 1, height: 1), n = min(outputs.count, outputCount)
        return (0..<n).map { i in
            switch arrangement {
            case .single, .mirror: return (i, all, .init())
            case .grid(let r, let c):
                let r = max(1, r), c = max(1, c)
                return (i, CGRect(x: Double(i % c) / Double(c), y: Double(i / c) / Double(r), width: 1 / Double(c), height: 1 / Double(r)), .init())
            case .edgeBlend(let o):
                // Projectors side by side; `o` is the shared part of one projector's picture.
                let o = min(max(o, 0), 0.5), total = Double(n) - Double(n - 1) * o
                return (i, CGRect(x: Double(i) * (1 - o) / total, y: 0, width: 1 / total, height: 1), .init(left: i > 0 ? o : 0, right: i < n - 1 ? o : 0))
            }
        }
    }
    /// Size of what one output shows.
    var outputSize: ProSize { let r = regions.first?.region ?? CGRect(x: 0, y: 0, width: 1, height: 1); return ProSize(size.width * r.width, size.height * r.height) }
    /// Makes the whole screen as large as its outputs of this size together.
    mutating func fill(_ one: ProSize) { let r = regions.first?.region ?? CGRect(x: 0, y: 0, width: 1, height: 1); size = ProSize((one.width / r.width).rounded(), (one.height / r.height).rounded()) }
    /// Changes the arrangement and keeps the picture on each output in shape: two displays side by side make a screen twice as wide.
    mutating func rearrange(_ a: Arrangement) { let one = outputSize; arrangement = a; fitOutputs(); fill(one) }
    /// Gives the arrangement as many outputs as it needs and keeps the ones already set up.
    mutating func fitOutputs() { while outputs.count < outputCount { outputs.append(OutputTarget()) } }
}
