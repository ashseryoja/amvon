import QtQuick
import Amvon.Design

/// One of a few fixed values. `options: [[value, "Title"], …]`. A dash when objects differ.
MenuField {
    id: root
    property var sheet
    property string key
    property var options: []
    property var value: sheet ? sheet.now[key] : undefined
    signal picked(var value)
    onPicked: v => { if (sheet) sheet.set(key, v) }
    text: { for (const o of options) if (o[0] === value) return o[1]; return "–" }
    items: () => options.map((o, i) => ({ id: i, title: o[1], checked: o[0] === value }))
    onChosen: i => picked(options[Number(i)][0])
}
