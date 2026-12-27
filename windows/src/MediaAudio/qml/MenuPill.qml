import QtQuick
import QtQuick.Templates as T
import Amvon.Design

/// A capsule that opens a menu.
T.AbstractButton {
    id: root
    property string label
    property bool quiet: false
    implicitWidth: words.implicitWidth + 35; implicitHeight: 28
    focusPolicy: Qt.TabFocus
    Accessible.name: label + ": " + text
    contentItem: Item {
        Text { id: words; x: 10; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, root.width - 35); text: root.text; font: DS.small; color: root.quiet ? DS.ink3 : DS.ink; elide: Text.ElideRight }
        Symbol { anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } name: "chevron.down"; size: 10; color: DS.ink3 }
    }
    background: Rectangle { radius: height / 2; color: root.down ? DS.pressed : DS.raised; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.label; shown: root.hovered && !root.down }
}
