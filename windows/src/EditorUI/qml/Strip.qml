import QtQuick
import Amvon.Design

/// A line of colours with a handle: hue or opacity, 0…1.
Item {
    id: root
    property string label
    property real value: 0
    property alias stops: ground.stops
    signal moved(real value)
    implicitHeight: 16
    activeFocusOnTab: true
    Accessible.role: Accessible.Slider
    Accessible.name: label
    Keys.onLeftPressed: moved(Math.max(0, value - 0.05))
    Keys.onRightPressed: moved(Math.min(1, value + 0.05))
    Rectangle { anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter } height: 10; radius: 5; border.color: root.activeFocus ? DS.line3 : DS.line2; gradient: Gradient { id: ground; orientation: Gradient.Horizontal } }
    Rectangle { x: root.value * (root.width - width); anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; radius: 7; color: DS.ink; border.color: DS.line3 }
    MouseArea { anchors.fill: parent; preventStealing: true; function at(m) { root.moved(Math.max(0, Math.min(1, (m.x - 7) / (width - 14)))) } onPressed: m => at(m); onPositionChanged: m => at(m) }
}
