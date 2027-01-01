import Amvon.Design
import Amvon.ShowUI

/// A `MenuButton` for one of the menus of `Menus`: `ShowChoice { name: "advance"; text: Show.changes.advance; label: "Auto-advance" }`
MenuButton {
    property string name
    property var what: null
    look: "pill"
    entries: () => Menus.rows(name, what)
    onChosen: id => Menus.run(id)
}
