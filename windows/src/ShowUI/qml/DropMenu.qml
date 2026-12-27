import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// A menu that looks like the other controls: current value and a small arrow.
AbstractButton {
    id: root
    property string symbol
    property string tip
    /// Which menu of `Menus` opens.
    property string menu
    property var what: null
    property real longest: 220
    implicitHeight: DS.height.control
    implicitWidth: line.implicitWidth + 2 * DS.space.l
    focusPolicy: Qt.TabFocus
    font: DS.small
    opacity: enabled ? 1 : 0.35
    Accessible.name: tip ? tip + ": " + text : text
    Accessible.role: Accessible.ButtonMenu
    onClicked: tree.show(menu, what, root)
    Keys.onDownPressed: tree.show(menu, what, root)
    contentItem: Item {
        Row {
            id: line
            anchors.centerIn: parent; spacing: DS.space.s
            Symbol { visible: root.symbol !== ""; anchors.verticalCenter: parent.verticalCenter; name: root.symbol; size: 13; color: DS.ink2 }
            Text { visible: root.text !== ""; anchors.verticalCenter: parent.verticalCenter; text: root.text; font: root.font; color: DS.ink2; elide: Text.ElideRight; width: Math.min(implicitWidth, root.longest) }
            Symbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.down"; size: 10; color: DS.ink3 }
        }
    }
    background: Rectangle { radius: height / 2; color: root.down || tree.visible ? DS.pressed : DS.raised; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.tip; shown: root.hovered && !tree.visible }
    MenuTree { id: tree }
}
