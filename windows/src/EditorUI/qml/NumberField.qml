import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A `NumberBox` that fills its column. With `sheet` and `key` it shows and changes one value of a property sheet, times `factor`; a dash stands there when objects differ.
NumberBox {
    id: root
    property var sheet
    property string key
    property real factor: 1
    Layout.fillWidth: true
    label: caption; decimals: 1; from: -100000; to: 100000
    value: sheet && sheet.now[key] !== undefined ? sheet.now[key] * factor : undefined
    onChanged: v => { if (sheet) sheet.set(key, v / factor) }
    // Undo of the slide while nothing is typed yet.
    Keys.onPressed: e => { if (sheet && text === shown && sheet.history(e.key, e.modifiers, e.nativeScanCode)) e.accepted = true }
}
