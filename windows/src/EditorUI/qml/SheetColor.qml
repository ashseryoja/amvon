import Amvon.Design

/// A `ColorWell` for one colour of a property sheet, or for any other with `color` and `onPicked`.
ColorWell {
    property var sheet
    property string key
    beside: true
    color: sheet ? sheet.now[key] : undefined
    onPicked: c => { if (sheet) sheet.set(key, c) }
}
