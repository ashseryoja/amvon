import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A short text that is applied on Return or when the field is left.
TextBox {
    id: root
    required property string label
    property var sheet
    property string key
    property string value: sheet && sheet.now[key] !== undefined ? sheet.now[key] : ""
    signal changed(string value)
    onChanged: v => { if (sheet) sheet.set(key, v) }
    Layout.fillWidth: true
    implicitWidth: 72
    placeholderText: label
    Accessible.name: label
    onValueChanged: text = value
    Component.onCompleted: text = value
    Keys.onPressed: e => { if (sheet && text === value && sheet.history(e.key, e.modifiers, e.nativeScanCode)) e.accepted = true }
    onEditingFinished: if (text !== value) changed(text)
    Tip { text: root.label; shown: root.hovered && !root.activeFocus }
}
