import AppKit
import ProFormat

public extension ProElement {
    /// A box of white words with the shadow and margins a new one has everywhere in the app.
    static func text(_ s: String, frame: ProRect, name: String, font: String = "Helvetica Neue", size: Double = 42) -> ProElement {
        var e = ProElement(name: name, frame: frame, rtf: Data())
        e.raw.set(4, int: 2)
        let look = RichText.attributes(font: font, size: size, color: .white)
        RichText.store(NSAttributedString(string: s, attributes: look), in: &e, emptyStyle: look)
        e.raw.edit([1, 13]) { m in m.edit([4]) { t in t.set(2, double: 315); t.set(3, double: 5); t.set(4, double: 5); t.set(5, message: ProColor.black.raw); t.set(6, double: 0.75) } }
        e.scroller = ProScroller(); e.raw.edit([9]) { $0.set(1, nil) }
        return e
    }
    /// The same box without its words. What is typed into it looks as they did.
    var emptied: ProElement { var e = self; RichText.store(NSAttributedString(), in: &e, emptyStyle: RichText.baseAttributes(self)); return e }
}

public extension ProSlide {
    /// What a new slide starts with: the boxes of its neighbour, empty, on the same background, so that both look alike.
    /// With no box of text beside it, it gets one, and words can be typed at once.
    static func empty(like near: ProSlide?, size: ProSize) -> ProSlide {
        var s = near ?? ProSlide(size: size); s.notesRTF = nil; s.transition = nil
        let boxes = s.elements.filter(\.isTextBox).map(\.emptied), w = s.size.width, h = s.size.height
        s.elements = boxes.isEmpty ? [.text("", frame: ProRect((w * 0.06).rounded(), (h * 0.1).rounded(), (w * 0.88).rounded(), (h * 0.8).rounded()), name: "Text", size: (h * 80 / 1080).rounded())] : boxes
        return s
    }
}
