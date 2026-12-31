import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A `Choice` that fills its column. With `sheet` and `key` it shows and changes one value of a property sheet.
Choice {
    property var sheet
    property string key
    Layout.fillWidth: true
    implicitWidth: 72
    value: sheet ? sheet.now[key] : undefined
    onPicked: v => { if (sheet) sheet.set(key, v) }
}
