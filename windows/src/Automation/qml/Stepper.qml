import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// A whole number: type it, use the arrow keys, or hold minus and plus. `offset` is added to what is shown.
Rectangle {
    id: root
    required property string label
    property int value
    property int from: 0
    property int to: 127
    property int offset: 0
    signal picked(int value)
    function put(v) { const n = Math.max(from, Math.min(to, v)); if (n !== value) picked(n) }
    function finish() { const n = parseInt(field.text, 10); if (!isNaN(n) && n - offset >= from && n - offset <= to) put(n - offset); field.text = String(value + offset) }
    implicitWidth: 84; implicitHeight: DS.height.control
    radius: height / 2; color: DS.raised; border.color: DS.line3; border.width: field.activeFocus ? 1 : 0
    IconButton { x: 3; anchors.verticalCenter: parent.verticalCenter; symbol: "minus"; label: "Lower " + root.label.toLowerCase(); size: 24; autoRepeat: true; enabled: root.value > root.from; onClicked: root.put(root.value - 1) }
    TextField {
        id: field
        anchors.centerIn: parent; width: 30; padding: 0; leftPadding: 0; rightPadding: 0
        horizontalAlignment: TextInput.AlignHCenter; verticalAlignment: TextInput.AlignVCenter
        font: DS.small; color: DS.ink; selectionColor: "#ffffff"; selectedTextColor: "#000000"; selectByMouse: true
        background: null
        Accessible.name: root.label
        Binding { target: field; property: "text"; value: String(root.value + root.offset); when: !field.activeFocus; restoreMode: Binding.RestoreNone }
        onEditingFinished: root.finish()
        Keys.onUpPressed: { root.put(root.value + 1); text = String(root.value + root.offset) }
        Keys.onDownPressed: { root.put(root.value - 1); text = String(root.value + root.offset) }
        ContextMenu.menu: TextMenu { field: field }
    }
    IconButton { anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter } symbol: "plus"; label: "Raise " + root.label.toLowerCase(); size: 24; autoRepeat: true; enabled: root.value < root.to; onClicked: root.put(root.value + 1) }
    HoverHandler { id: hover }
    Tip { text: root.label; shown: hover.hovered && !field.activeFocus }
}
