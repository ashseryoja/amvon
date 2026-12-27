import QtQuick.Layouts
import Amvon.Design

/// A switch for one value of a property sheet.
Toggle {
    property var sheet
    property string key
    Layout.fillWidth: true
    checked: sheet ? sheet.now[key] === true : false
    onToggled: if (sheet) sheet.set(key, checked)
}
