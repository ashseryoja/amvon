import QtQuick
import Amvon.Design

/// Rare actions of a panel: put a DSMenu inside as `menu`.
IconButton {
    id: root
    property DSMenu menu
    symbol: "ellipsis"; label: "More"
    onClicked: menu.popup(root, width - menu.width, height + 4)
    Keys.onDownPressed: menu.popup(root, width - menu.width, height + 4)
}
