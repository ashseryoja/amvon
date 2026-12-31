import Amvon.Design
import Amvon.Screens

/// One of the menus of `Setup` at the pointer: `menu.at(id)`, or under a button: `menu.at("", button)`.
ListMenu {
    property string name
    function at(argument, button) { show(Setup.menu(name, argument), button) }
    onChosen: id => Setup.pick(id)
}
