import Amvon.Design
import Amvon.Interchange

/// A style for new slides. `path`: the setting it belongs to.
MenuButton {
    id: root
    required property string path
    property var choice
    look: "pill"; label: "Style"; symbol: "paintpalette"
    text: { Interchange.themes; return Interchange.themeTitle(choice || {}) }
    entries: () => {
        Interchange.loadThemes()
        const pair = (t, s) => JSON.stringify([t.name, s.id]), isNow = (t, s) => !!choice && choice.theme === t.name && (t.slides.length === 1 || choice.slideID === s.id)
        const themes = Interchange.themes.map(t => t.slides.length === 1 ? { id: pair(t, t.slides[0]), title: t.title, checked: isNow(t, t.slides[0]) } : { title: t.title, items: t.slides.map(s => ({ id: pair(t, s), title: s.name, checked: isNow(t, s) })) })
        return [{ id: JSON.stringify(["", ""]), title: "Plain", checked: !choice }].concat(themes.length ? [{ line: true }] : [], themes)
    }
    onChosen: id => { const c = JSON.parse(id); Interchange.setTheme(path, c[0], c[1]) }
}
