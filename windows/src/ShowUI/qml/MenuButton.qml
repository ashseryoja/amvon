import QtQuick
import Amvon.Design

/// An icon that opens one of the menus.
IconButton {
    id: root
    property string menu
    property var what: null
    onClicked: tree.show(menu, what, root)
    MenuTree { id: tree }
}
