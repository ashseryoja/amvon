import Foundation
import ProFormat

public extension ProPresentation {
    /// True when the slides of this presentation go to the announcements layer: over the main slides, and without replacing them.
    /// Kept in the file, where ProPresenter keeps it too.
    var isAnnouncement: Bool {
        get { raw.int(19) == 1 }
        set { guard newValue != isAnnouncement else { return }; raw.set(19, int: newValue ? 1 : nil) }
    }
    /// The same answer straight from a file, without reading its slides.
    static func isAnnouncement(_ file: Data) -> Bool { (try? WireMessage(data: file))?.int(19) == 1 }
}
