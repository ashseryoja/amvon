import QtQuick
import QtQuick.Controls.Basic

/// A symbol-only button. `label` is required: it is the tooltip and the name screen readers say.
AbstractButton {
    id: root
    required property string symbol
    required property string label
    property bool active: false
    property color tint: "transparent"
    property real size: DS.height.control
    property string key
    implicitWidth: size; implicitHeight: size
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.name: label
    Accessible.role: Accessible.Button
    contentItem: Item {
        Symbol { anchors.centerIn: parent; name: root.symbol; size: Math.round(root.size * 0.54); color: root.active ? "#000000" : root.tint.a > 0 ? root.tint : root.hovered ? DS.ink : DS.ink2 }
    }
    background: Rectangle {
        radius: height / 2
        color: root.active ? "#ffffff" : root.down || root.hovered ? DS.pressed : "transparent"
        border.color: DS.line3; border.width: root.visualFocus ? 1 : 0
        Behavior on color { ColorAnimation { duration: DS.quick } }
    }
    Tip { text: root.label; key: root.key; shown: root.hovered && !root.down }
}
