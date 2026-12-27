import QtQuick
import QtQuick.Templates as T
import Amvon.Design

/// The name of what is shown. With `isMenu` the others are behind it.
T.AbstractButton {
    id: root
    property bool isMenu: true
    property string tip
    /// A click does something else than opening a menu.
    property bool symbolless: false
    readonly property real extra: isMenu && !symbolless ? 16 : 0
    font: DS.strong
    implicitWidth: words.implicitWidth + extra + 8; implicitHeight: 28
    enabled: isMenu
    focusPolicy: isMenu ? Qt.TabFocus : Qt.NoFocus
    Accessible.name: tip ? tip + ": " + text : text
    contentItem: Item {
        Text { id: words; x: 4; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, root.width - 8 - root.extra); text: root.text; font: root.font; color: DS.ink; elide: Text.ElideRight }
        Symbol { visible: root.extra > 0; anchors { left: words.right; leftMargin: 6; verticalCenter: parent.verticalCenter } name: "chevron.down"; size: 10; color: DS.ink3 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.hovered && root.isMenu ? DS.hover : "transparent"; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.tip; shown: root.isMenu && root.hovered && !root.down }
}
