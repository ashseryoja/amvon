import QtQuick
import QtQuick.Controls.Basic

/// A number to type, step with the arrow keys (Shift: ten steps) or drag sideways. `onChanged: v => model.size = v`. With `optional` it may be empty: then `changed(NaN)` comes.
TextField {
    id: root
    property real value: 0
    property real from: -1000000
    property real to: 1000000
    property real step: 1
    property int decimals: 0
    property string unit
    property bool optional: false
    signal changed(real value)
    implicitWidth: 72; implicitHeight: DS.height.control
    leftPadding: DS.space.m; rightPadding: unit ? units.implicitWidth + 12 : DS.space.m; topPadding: 0; bottomPadding: 0
    horizontalAlignment: TextInput.AlignRight; verticalAlignment: TextInput.AlignVCenter
    font: DS.body; color: DS.ink; placeholderTextColor: DS.ink4; selectionColor: "#ffffff"; selectedTextColor: "#000000"; selectByMouse: true
    function show(v) { return isNaN(v) ? "" : String(Number(v.toFixed(decimals))).replace(".", Qt.locale().decimalPoint) }
    /// Comma or point, whatever this country writes.
    function read(t) { return Number(t.trim().replace(",", ".")) }
    function put(v) { const n = Math.max(from, Math.min(to, v)); text = show(n); if (n !== value) changed(n) }
    function finish() {
        const t = text.trim()
        if (t === "" && optional) { if (!isNaN(value)) changed(NaN); return }
        const v = read(t)
        if (t === "" || isNaN(v)) text = show(value); else put(v)
    }
    Binding { target: root; property: "text"; value: root.show(root.value); when: !root.activeFocus; restoreMode: Binding.RestoreNone }
    onActiveFocusChanged: if (activeFocus) selectAll()
    onEditingFinished: finish()
    Keys.onUpPressed: e => put((read(text) || 0) + step * (e.modifiers & Qt.ShiftModifier ? 10 : 1))
    Keys.onDownPressed: e => put((read(text) || 0) - step * (e.modifiers & Qt.ShiftModifier ? 10 : 1))
    background: Rectangle {
        radius: DS.radius.s; color: DS.well; border.color: root.activeFocus ? DS.line3 : DS.line
        Text { id: units; visible: root.unit !== ""; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: root.unit; font: DS.small; color: DS.ink3 }
    }
    ContextMenu.menu: TextMenu { field: root }
}
