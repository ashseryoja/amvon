import QtQuick
import Amvon.Design

/// A round piece of a colour; undefined when objects have several.
Item {
    id: root
    property var color
    property real size: 22
    readonly property bool known: color !== undefined && color !== null
    implicitWidth: size; implicitHeight: size
    // Half light and half dark behind a colour that lets something through.
    Item { visible: root.known && root.color.a < 1; anchors.fill: parent; Rectangle { anchors.fill: parent; radius: width / 2; color: DS.bg } Item { width: parent.width / 2; height: parent.height; clip: true; Rectangle { width: root.width; height: root.height; radius: width / 2; color: DS.ink } } }
    Rectangle { anchors.fill: parent; radius: width / 2; color: root.known ? root.color : "transparent"; border.color: DS.line3 }
    Text { visible: !root.known; anchors.centerIn: parent; text: "?"; font: DS.small; color: DS.ink3 }
}
