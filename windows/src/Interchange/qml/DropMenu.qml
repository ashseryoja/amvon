import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// A choice that opens a menu: put a DSMenu inside as `menu`.
AbstractButton {
    id: root
    property string symbol
    property string tip
    property DSMenu menu
    property real widest: 320
    implicitHeight: DS.height.control
    implicitWidth: Math.min(widest, line.implicitWidth + 2 * DS.space.l)
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ButtonMenu; Accessible.name: tip ? tip + ": " + text : text
    function show() { if (!menu) return; menu.minimumWidth = Math.max(180, width); menu.popup(root, 0, height + 4) }
    onClicked: show()
    Keys.onDownPressed: show()
    contentItem: Item {
        implicitWidth: line.implicitWidth
        Row {
            id: line
            anchors.centerIn: parent; spacing: DS.space.s
            Symbol { id: mark; visible: root.symbol !== ""; anchors.verticalCenter: parent.verticalCenter; name: root.symbol; size: 13; color: DS.ink2 }
            Text { anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, root.widest - 2 * DS.space.l - 10 - DS.space.s - (mark.visible ? 13 + DS.space.s : 0)); text: root.text; font: DS.small; color: DS.ink2; elide: Text.ElideMiddle }
            Symbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.down"; size: 10; color: DS.ink3 }
        }
    }
    background: Rectangle { radius: height / 2; color: DS.raised; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0; Rectangle { anchors.fill: parent; radius: height / 2; color: DS.hover; visible: root.hovered } }
    Tip { text: root.tip; shown: root.hovered && !(root.menu && root.menu.visible) }
}
