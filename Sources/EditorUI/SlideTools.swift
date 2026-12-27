import Core
import Foundation
import ProFormat
import Render

/// Changes to whole slides and presentations, apart from any view.
enum SlideTools {
    /// A new canvas size. With `scaling` everything on the slide keeps its place and proportion.
    static func resize(_ s: inout ProSlide, to size: ProSize, scaling: Bool) {
        let old = s.size; guard old != size, size.width >= 1, size.height >= 1 else { return }
        s.size = size; guard scaling, old.width > 0, old.height > 0 else { return }
        let kx = size.width / old.width, ky = size.height / old.height, k = min(kx, ky)
        s.elements = s.elements.map { e in
            var e = e; let f = e.frame, keeps = e.isAspectLocked || e.rotation != 0 || e.fillMedia != nil && !(f.width >= old.width && f.height >= old.height)
            let w = f.width * (keeps ? k : kx), h = f.height * (keeps ? k : ky), cx = (f.x + f.width / 2) * kx, cy = (f.y + f.height / 2) * ky
            e.setFrame(ProRect(cx - w / 2, cy - h / 2, w, h))
            if abs(k - 1) > 1e-6 {
                let t = RichText.styled(e); if t.length > 0 { RichText.store(RichText.scaled(t, by: k), in: &e) } else if let size = e.fontSize { e.fontSize = size * k }
                let m = e.margins; if m != ProInsets() { e.margins = ProInsets(left: m.left * k, right: m.right * k, top: m.top * k, bottom: m.bottom * k) }
                if e.strokeEnabled { e.strokeWidth *= k }
            }
            return e
        }
        if !s.guides.isEmpty { s.guides = s.guides.map { var g = $0; g.position *= g.isVertical ? kx : ky; return g } }
    }
    /// Changes every slide of a presentation.
    static func eachSlide(_ p: inout ProPresentation, _ f: (inout ProSlide) -> Void) {
        for i in p.cues.indices { if var s = p.cues[i].slide { let old = s; f(&s); if s != old { p.cues[i].slide = s } } }
    }
    /// Puts a theme slide's look on a slide and writes it as the slide's own.
    static func apply(_ theme: ProSlide, to slide: ProSlide, background: Bool = true) -> ProSlide {
        let mine = Set(slide.elements.map(\.id))
        var s = Theming.apply(theme, to: slide), builds: [String: String] = [:], ids: [String: String] = [:], list = s.elements
        for i in list.indices {
            if mine.contains(list[i].id) {
                // Builds that came with the theme get their own identity on every slide.
                if var b = list[i].buildIn, slide.element(list[i].id)?.buildIn?.id != b.id { let n = newProID(); builds[b.id] = n; b.id = n; list[i].buildIn = b }
                if var b = list[i].buildOut, slide.element(list[i].id)?.buildOut?.id != b.id { let n = newProID(); builds[b.id] = n; b.id = n; list[i].buildOut = b }
            } else {
                let old = list[i].id, n = list[i].withNewIdentity(); list[i] = n.element; ids[old] = n.element.id; builds.merge(n.builds) { $1 }
                list[i].raw.set(4, int: 1) // came with a theme, so the next theme may replace it
            }
        }
        if list != s.elements { s.elements = list }
        if !builds.isEmpty { s.buildOrder = s.buildOrder.map { builds[$0] ?? $0 } }
        if background { s.drawsBackground = theme.drawsBackground; s.background = theme.background }
        return s
    }
}
