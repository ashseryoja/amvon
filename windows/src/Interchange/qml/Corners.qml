import QtQuick
import Amvon.Design

/// Rounds a picture that cannot be cut: covers its corners with the colour of the panel, and draws the line around it.
Item {
    id: root
    property real radius: DS.radius.m
    Repeater {
        model: 4
        Item {
            required property int index
            x: index % 2 ? root.width - root.radius : 0; y: index > 1 ? root.height - root.radius : 0
            width: root.radius; height: root.radius; clip: true
            Rectangle { x: (parent.index % 2 ? -root.radius : 0) - 8; y: (parent.index > 1 ? -root.radius : 0) - 8; width: 2 * root.radius + 16; height: width; radius: root.radius + 8; color: "transparent"; border.width: 8; border.color: DS.panel }
        }
    }
    Rectangle { anchors.fill: parent; radius: root.radius; color: "transparent"; border.color: DS.line }
}
