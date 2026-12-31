import QtQuick
import Amvon.Design
import Amvon.Render

/// The family of the letters, with a list in which every font shows itself. `FontField { family: page.family; onPicked: f => page.family = f }`
PickList {
    id: root
    /// Empty: the chosen texts have several.
    property string family
    /// The font of the file is not installed on this computer.
    property bool isMissing: false
    /// When the text has letters that not every font can draw: those that can, they come first.
    property var fitting: []
    label: "Font"
    text: family
    placeholder: "Several fonts"
    value: family
    warns: isMissing
    tip: isMissing ? "“" + family + "” is not installed here. The slide shows a similar font and keeps the name." : "Font"
    prompt: "Search fonts"
    nothing: "No font has this in its name"
    find: words => FontList.find(words, fitting)
    onPicked: f => FontList.remember(f)
}
