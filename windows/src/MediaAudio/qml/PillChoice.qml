import QtQuick
import Amvon.Design

/// A `Select` in the form of a capsule, as wide as what is chosen.
Select {
    id: root
    property string label
    property real most: 220
    implicitHeight: 28
    implicitWidth: Math.min(Math.ceil(words.implicitWidth), most) + 35
    Accessible.name: label + ": " + shown
    contentItem: Item {
        Row {
            id: line
            anchors.centerIn: parent; spacing: 5
            Text { id: words; anchors.verticalCenter: parent.verticalCenter; text: root.shown || "Choose"; font: DS.small; color: DS.ink; elide: Text.ElideRight; width: Math.min(Math.ceil(implicitWidth), Math.max(20, root.width - 35)) }
            Symbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.down"; size: 10; color: DS.ink3 }
        }
    }
    background: Rectangle { radius: height / 2; color: root.down ? DS.pressed : DS.raised; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.label; shown: root.hovered && !root.down }
}
