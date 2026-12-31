import QtQuick.Layouts
import Amvon.Render

/// The font of a property sheet.
FontField {
    property var sheet
    Layout.fillWidth: true
    beside: true
    family: sheet.now.family || ""
    isMissing: sheet.now.fontMissing === true
    onPicked: f => sheet.set("family", f)
}
