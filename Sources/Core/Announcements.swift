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
    /// True for passages of the Bible: the file names the book they are from. The style of a screen makes their words fit, however long they are.
    var isScripture: Bool { raw.message(15) != nil }
    /// The same for one slide: verses may also stand among the words of a song.
    func isScripture(_ c: ProCue) -> Bool { isScripture || c.isScripture }
}
public extension ProCue {
    /// A slide with a passage of the Bible, pasted into another presentation. It keeps the look of verses there. ProPresenter has no such mark on a slide, so it is a field of our own (50001), which it skips.
    var isScripture: Bool {
        get { raw.int(50001) == 1 }
        set { guard newValue != isScripture else { return }; raw.set(50001, int: newValue ? 1 : nil) }
    }
}
