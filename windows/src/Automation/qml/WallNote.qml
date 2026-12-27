import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// What the firewall of Windows does to other devices, and the way to its settings. Nothing is there while all is well.
ColumnLayout {
    id: root
    property var words: ({})
    signal helpWanted(string action)
    visible: !!words.text
    Layout.fillWidth: true
    spacing: DS.space.s
    StateLine { words: root.words }
    DSButton { visible: !!root.words.action; text: root.words.action || ""; kind: "outline"; tip: "Opens the settings of Windows"; onClicked: root.helpWanted(root.words.action) }
}
