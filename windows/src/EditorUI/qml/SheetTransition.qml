import QtQuick.Layouts
import Amvon.Render

/// A transition of a property sheet. `inherited`: the words for taking the one from above, where there is one.
TransitionFields {
    property var sheet
    property string key
    Layout.fillWidth: true
    value: sheet ? sheet.now[key] : undefined
    onTaken: v => sheet.set(key, v === null ? { inherit: true } : v)
}
