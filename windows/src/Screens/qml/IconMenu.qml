import QtQuick
import Amvon.Design

/// A symbol that opens a menu.
IconButton {
    id: root
    property alias name: menu.name
    property alias argument: menu.argument
    onClicked: menu.show(root)
    Keys.onDownPressed: menu.show(root)
    ChoiceMenu { id: menu; name: "" }
}
