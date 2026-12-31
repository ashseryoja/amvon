import Amvon.Design
import Amvon.Screens

/// A `MenuButton` for one of the menus of `Setup`: `SetupChoice { label: "Format"; name: "format"; text: page.format }`
MenuButton {
    property string name
    property string argument
    entries: () => Setup.menu(name, argument)
    onChosen: id => Setup.pick(id)
}
