import AppKit
import Core
import ProFormat
import Render

/// Checks a theme slide against its screen and a song: which boxes nobody can see, and which slides do not fit.
enum ThemeFit {
    struct Outside: Equatable, Sendable { var name: String; /// Part of the box that is off the screen, 0…1.
        var hidden: Double }
    struct Overflow: Equatable, Identifiable, Sendable { var id: String { cue + box }; var cue: String, position: Int, group: String, box: String, words: String, /// How many times too high the text is.
        excess: Double }

    static func outside(_ theme: ProSlide) -> [Outside] {
        theme.elements.filter { !$0.isHidden }.compactMap { e in
            let f = e.frame, all = f.width * f.height
            guard all > 0 else { return nil }
            let w = max(0, min(f.x + f.width, theme.size.width) - max(f.x, 0)), h = max(0, min(f.y + f.height, theme.size.height) - max(f.y, 0)), hidden = 1 - w * h / all
            return hidden > 0.02 ? Outside(name: e.name.isEmpty ? "Unnamed" : e.name, hidden: hidden) : nil
        }
    }
    /// Slides whose text is cut off in the theme's boxes. Boxes outside the screen do not count: nobody sees them.
    static func overflows(_ theme: ProSlide, _ song: [(group: ProGroup, cue: ProCue)]) -> [Overflow] {
        let unseen = Set(outside(theme).filter { $0.hidden > 0.98 }.map(\.name)); var seen = Set<String>(), out: [Overflow] = []
        for (i, s) in song.enumerated() where seen.insert(s.cue.id).inserted {
            guard let slide = s.cue.slide else { continue }
            let styled = Theming.apply(theme, to: slide), outsideBox = unseen
            for e in styled.elements where e.isTextBox && !outsideBox.contains(e.name.isEmpty ? "Unnamed" : e.name) && RichText.overflows(e) {
                let l = TextLayout(e)
                out.append(Overflow(cue: s.cue.id, position: i + 1, group: s.group.name, box: e.name, words: l.text.string.replacingOccurrences(of: "\n", with: " "), excess: l.height / max(l.area.height, 1)))
            }
        }
        return out
    }
    /// Boxes of a theme slide that cut long text instead of making it smaller.
    static func boxesWithoutShrinking(_ theme: ProSlide) -> [String] { theme.elements.filter { $0.isTextBox && ($0.textScaling == .none || $0.textScaling == .fontUp) }.map(\.name) }

    enum SaveError: LocalizedError { case missing, unreadable
        var errorDescription: String? { switch self { case .missing: "This theme slide no longer exists."; case .unreadable: "The theme could not be checked after the change, so nothing was saved." } } }
    /// Lets the boxes of one theme slide make long text smaller. Keeps a copy of the theme file first and touches nothing else in it.
    @MainActor static func turnOnShrinking(_ ref: ThemeReference, in ws: Workspace) throws {
        let url = ws.themesURL.appendingPathComponent(ref.theme).appendingPathComponent("Theme"), old = try Data(contentsOf: url)
        var theme = try ProTheme(data: old)
        guard let i = theme.slides.firstIndex(where: { $0.id == ref.slideID }) else { throw SaveError.missing }
        theme.slides[i].slide.elements = theme.slides[i].slide.elements.map { e in
            var e = e
            if e.isTextBox { if e.textScaling == .none { e.textScaling = .fontDown } else if e.textScaling == .fontUp { e.textScaling = .fontBoth } }
            return e
        }
        let new = theme.encoded()
        guard try ProTheme(data: new).slides.map(\.id) == theme.slides.map(\.id) else { throw SaveError.unreadable }
        try FileManager.default.createDirectory(at: ws.backupsURL, withIntermediateDirectories: true)
        let stamp = ISO8601DateFormatter().string(from: Date()).replacingOccurrences(of: ":", with: "-")
        try old.write(to: ws.backupsURL.appendingPathComponent("Theme \(ref.theme.replacingOccurrences(of: "/", with: "-")) \(stamp)"), options: .atomic)
        try new.write(to: url, options: .atomic)
    }
}
