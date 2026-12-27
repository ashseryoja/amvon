import QtQuick
import Amvon.Design
import Amvon.Automation

IconButton {
    required property string words
    required property string what
    symbol: "doc.on.doc"; label: "Copy " + what; size: 26
    onClicked: Automation.copy(words)
}
