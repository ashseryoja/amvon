import Foundation

/// Moments of a timeline as people write them.
enum TimeText {
    static func write(_ s: Double) -> String { let c = Int((max(0, s) * 100).rounded(.down)); return c >= 360_000 ? String(format: "%d:%02d:%02d.%02d", c / 360_000, c / 6000 % 60, c / 100 % 60, c % 100) : String(format: "%d:%02d.%02d", c / 6000, c / 100 % 60, c % 100) }
    /// Reads `75.5`, `1:15.5` or `1:02:03`.
    static func read(_ s: String) -> Double? {
        let p = s.replacingOccurrences(of: ",", with: ".").split(separator: ":", omittingEmptySubsequences: false).map { Double($0) }
        guard !p.isEmpty, p.count <= 3, !p.contains(where: { $0 == nil || $0! < 0 || !$0!.isFinite }) else { return nil }
        let v = p.reduce(0) { $0 * 60 + $1! }
        return v < 86400 ? v : nil
    }
}
