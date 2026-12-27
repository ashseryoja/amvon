import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

AbstractButton {
    id: root
    property string symbol
    property string key
    property string label
    property bool on: false
    /// The one for everything: white as soon as there is something to take away.
    property bool isAll: false
    readonly property color inkColor: isAll && on ? "#000000" : on ? DS.ink : DS.ink4
    implicitWidth: 20; implicitHeight: 40
    focusPolicy: Qt.TabFocus
    Accessible.name: label
    Accessible.description: on ? "Showing" : "Empty"
    contentItem: Item {
        Symbol { x: (parent.width - width) / 2; y: 6; name: root.symbol; size: 16; color: root.inkColor }
        Text { x: (parent.width - width) / 2; y: 24; text: root.key; font: DS.text(9, Font.Medium); color: root.isAll ? root.inkColor : root.on ? DS.ink2 : DS.ink4 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.isAll ? (root.on ? DS.white(root.down ? 0.75 : root.hovered ? 0.9 : 1) : DS.raised) : root.on || root.down ? DS.pressed : root.hovered ? DS.hover : "transparent"; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.label; key: root.key; shown: root.hovered && !root.down }
}
