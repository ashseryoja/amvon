import Amvon.Design
import Amvon.ShowUI

/// One of the menus of `Menus`: `menu.of("slide", key)` at the pointer, or `menu.of("view", null, button)` under a button.
ListMenu {
    function of(name, what, button) { show(Menus.rows(name, what === undefined ? null : what), button) }
    onChosen: id => Menus.run(id)
}
