import AppKit
import ProFormat
import Render

/// Text of slides, without styling.
enum Plain {
    static func text(_ e: ProElement) -> String { normal(RichText.plain(e)) }
    static func normal(_ s: String) -> String {
        s.replacingOccurrences(of: "\u{2028}", with: "\n").replacingOccurrences(of: "\u{2029}", with: "\n").replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n").trimmingCharacters(in: .whitespacesAndNewlines)
    }
}
