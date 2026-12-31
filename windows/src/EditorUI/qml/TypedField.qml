import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A short text that fills its column, taken over when typing ends. With `sheet` and `key` it is one value of a property sheet.
ValueBox {
    id: root
    property var sheet
    property string key
    Layout.fillWidth: true
    implicitWidth: 72; horizontalAlignment: TextInput.AlignLeft
    placeholderText: label
    value: sheet && sheet.now[key] !== undefined ? sheet.now[key] : ""
    onTaken: v => { if (sheet) sheet.set(key, v) }
    // Undo of the slide while nothing is typed yet.
    Keys.onPressed: e => { if (sheet && text === shown && sheet.history(e.key, e.modifiers, e.nativeScanCode)) e.accepted = true }
}
