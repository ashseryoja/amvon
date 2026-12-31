import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.Screens

/// The Look on air, one click away in the bar.
AbstractButton {
    id: root
    readonly property var live: Setup.looks.live
    implicitHeight: DS.height.control
    implicitWidth: row.implicitWidth + 2 * DS.space.l
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ButtonMenu
    Accessible.name: "Look: " + (live.name || "")
    onClicked: menu.at("", root)
    Keys.onDownPressed: menu.at("", root)
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent; spacing: DS.space.s
            Symbol { anchors.verticalCenter: parent.verticalCenter; name: "square.3.layers.3d"; size: 14; color: DS.ink }
            Text { anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, 160); text: (root.live.name || "") + (root.live.edited ? " •" : ""); font: DS.strong; color: DS.ink; elide: Text.ElideRight }
            Symbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.down"; size: 11; color: DS.ink3 }
        }
    }
    background: Rectangle { radius: height / 2; color: root.down ? DS.pressed : root.hovered ? DS.hover : "transparent"; border.color: root.visualFocus || menu.visible ? DS.line3 : DS.line2 }
    Tip { text: root.live.edited ? "Look, with changes that are not saved" : "Look"; shown: root.hovered && !menu.visible }
    SetupMenu { id: menu; name: "looks" }
}
