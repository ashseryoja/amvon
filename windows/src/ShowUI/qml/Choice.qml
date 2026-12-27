import QtQuick
import Amvon.Design

/// A `Select` in the form of a capsule, as wide as what is chosen.
Select {
    id: root
    implicitWidth: line.implicitWidth + 2 * DS.space.l
    contentItem: Item {
        Row {
            id: line
            anchors.centerIn: parent; spacing: DS.space.s
            Text { anchors.verticalCenter: parent.verticalCenter; text: root.shown || root.placeholder; font: DS.small; color: DS.ink2; elide: Text.ElideRight; width: Math.min(implicitWidth, 220) }
            Symbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.down"; size: 10; color: DS.ink3 }
        }
    }
    background: Rectangle { radius: height / 2; color: root.down ? DS.pressed : DS.raised; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
}
