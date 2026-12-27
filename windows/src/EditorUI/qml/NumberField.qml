import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// A number that can be typed, stepped with the arrow keys, or dragged by its caption. Shows a dash when objects differ.
/// With `sheet` and `key` it shows and changes one value of a property sheet, times `factor`.
TextField {
    id: root
    property string caption
    property string label: caption
    property string unit
    property var sheet
    property string key
    property real factor: 1
    /// Undefined when several objects differ.
    property var value: sheet && sheet.now[key] !== undefined ? sheet.now[key] * factor : undefined
    property real from: -100000
    property real to: 100000
    property real step: 1
    property int decimals: 1
    signal changed(real value)
    onChanged: v => { if (sheet) sheet.set(key, v / factor) }
    function show(v) { return v === undefined || v === null || isNaN(v) ? "" : String(Number(Number(v).toFixed(decimals))) }
    function read() { const t = text.trim().replace(",", "."); return t === "" ? NaN : Number(t) }
    function put(v) { const n = Math.max(from, Math.min(to, v)); text = show(n); if (value === undefined || Math.abs(value - n) > 1e-9) changed(n) }
    function finish() { const v = read(); if (isNaN(v)) text = show(value); else if (show(value) !== text) put(v) }
    onValueChanged: if (!activeFocus || read() !== value) text = show(value)
    Component.onCompleted: text = show(value)

    Layout.fillWidth: true
    implicitWidth: Math.max(72, leftPadding + rightPadding + 34); implicitHeight: DS.height.control
    leftPadding: DS.space.m + (caption ? words.implicitWidth + 5 : 0); rightPadding: DS.space.m + (unit ? units.implicitWidth + 5 : 0); topPadding: 0; bottomPadding: 0
    horizontalAlignment: TextInput.AlignRight; verticalAlignment: TextInput.AlignVCenter
    font: DS.body; color: DS.ink; placeholderText: "–"; placeholderTextColor: DS.ink; selectionColor: DS.ink; selectedTextColor: DS.bg; selectByMouse: true
    opacity: enabled ? 1 : 0.35
    Accessible.name: label
    onEditingFinished: finish()
    onActiveFocusChanged: if (activeFocus) selectAll()
    Keys.onPressed: e => { if (sheet && text === show(value) && sheet.history(e.key, e.modifiers, e.nativeScanCode)) e.accepted = true }
    Keys.onUpPressed: e => { finish(); put((read() || 0) + step * (e.modifiers & Qt.ShiftModifier ? 10 : 1)) }
    Keys.onDownPressed: e => { finish(); put((read() || 0) - step * (e.modifiers & Qt.ShiftModifier ? 10 : 1)) }
    background: Rectangle {
        radius: DS.radius.s; color: DS.well; border.color: root.activeFocus ? DS.line3 : DS.line
        Text { id: words; visible: root.caption !== ""; x: DS.space.m; anchors.verticalCenter: parent.verticalCenter; text: root.caption; font: DS.small; color: DS.ink3 }
        Text { id: units; visible: root.unit !== ""; anchors { right: parent.right; rightMargin: DS.space.m; verticalCenter: parent.verticalCenter } text: root.unit; font: DS.small; color: DS.ink4 }
    }
    MouseArea {
        width: root.caption ? root.leftPadding : 0; height: root.height
        cursorShape: Qt.SizeHorCursor; preventStealing: true
        property real start; property real was: NaN
        onPressed: m => { start = mapToGlobal(m.x, m.y).x; was = root.value === undefined ? NaN : root.value }
        onPositionChanged: m => { const d = mapToGlobal(m.x, m.y).x - start; if (!isNaN(was) && Math.abs(d) > 1) root.put(was + Math.round(d / 2) * root.step) }
        onClicked: { root.forceActiveFocus(); root.selectAll() }
    }
    Tip { text: root.label === root.caption ? "" : root.label; shown: root.hovered && !root.activeFocus }
    ContextMenu.menu: TextMenu { field: root }
}
