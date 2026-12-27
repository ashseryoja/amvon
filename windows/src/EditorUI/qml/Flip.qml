import Amvon.Design

/// An icon that is lit while a value of a property sheet is on.
IconButton {
    property var sheet
    property string key
    active: sheet ? sheet.now[key] === true : false
    onClicked: if (sheet) sheet.set(key, !active)
}
