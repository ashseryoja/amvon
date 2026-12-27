import Foundation
import Core
import ProFormat

/// How this workspace shows and drives slides. Saved with the workspace, so another one can differ.
struct ShowOptions: Codable, Equatable {
    enum Style: String, Codable, CaseIterable { case grid, list, text }
    var style = Style.grid
    var size = 210.0
    /// Draw thumbnails in the theme the current Look gives the previewed screen. Off: slides are shown as they are in the file, like in ProPresenter.
    var usesTheme = false
    var showsMedia = true
    /// False: a click only selects, a double-click shows.
    var clickShows = true
    /// After the last slide, go on with the next playlist entry.
    var continuesPlaylist = true
    /// Edits to the slide on air reach the outputs at once.
    var updatesLive = true
    var slideSize = ProSize(1920, 1080)
    var transition = Transition()
    var previewScreen: UUID?
    var sourcesHeight = 270.0

    /// `themedGrid` was `usesTheme` while it was on by default; that stored value was nobody's choice, so it is not read.
    enum CodingKeys: String, CodingKey { case style, size, usesTheme = "themedGrid", showsMedia, clickShows, continuesPlaylist, updatesLive, slideSize, transition, previewScreen, sourcesHeight }
    init() {}
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self), n = ShowOptions()
        func v<T: Decodable>(_ k: CodingKeys, _ or: T) -> T { (try? c.decodeIfPresent(T.self, forKey: k)) ?? or }
        style = v(.style, n.style); size = min(max(v(.size, n.size), 120), 520); usesTheme = v(.usesTheme, false); showsMedia = v(.showsMedia, true)
        clickShows = v(.clickShows, true); continuesPlaylist = v(.continuesPlaylist, true); updatesLive = v(.updatesLive, true)
        slideSize = v(.slideSize, n.slideSize); transition = v(.transition, n.transition); previewScreen = v(.previewScreen, nil as UUID?); sourcesHeight = v(.sourcesHeight, n.sourcesHeight)
    }
}

extension Transition.Kind {
    var title: String {
        switch self { case .cut: "Cut"; case .dissolve: "Dissolve"; case .fadeThroughBlack: "Fade through black"; case .slideLeft: "Slide left"; case .slideRight: "Slide right"
        case .slideUp: "Slide up"; case .slideDown: "Slide down"; case .zoom: "Zoom"; case .wipe: "Wipe" }
    }
}
extension Transition { var text: String { kind == .cut ? "Cut" : "\(kind.title), \(duration.formatted(.number.precision(.fractionLength(0...2)))) s" } }
