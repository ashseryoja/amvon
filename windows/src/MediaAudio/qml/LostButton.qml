import QtQuick
import QtQuick.Templates as T
import Amvon.Design

/// How many files are not where they were. A click searches for them.
T.AbstractButton {
    id: root
    implicitWidth: line.implicitWidth + 8; implicitHeight: 28
    focusPolicy: Qt.TabFocus
    Accessible.name: text
    contentItem: Item { Row { id: line; anchors.centerIn: parent; spacing: 5; Symbol { anchors.verticalCenter: parent.verticalCenter; name: "questionmark.folder"; size: 14; color: DS.bad } Text { anchors.verticalCenter: parent.verticalCenter; text: root.text; font: DS.small; color: DS.bad } } }
    background: Rectangle { radius: DS.radius.s; color: root.hovered ? DS.hover : "transparent"; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: "Search a folder for missing files"; shown: root.hovered && !root.down }
}
