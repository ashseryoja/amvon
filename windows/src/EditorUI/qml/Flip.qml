import Amvon.Design

/// An icon that is lit while a value of a property sheet is on.
IconButton {
    property var sheet
    property string what
    active: sheet ? sheet.now[what] === true : false
    onClicked: if (sheet) sheet.set(what, !active)
}
