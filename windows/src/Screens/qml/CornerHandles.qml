import QtQuick
import QtQuick.Shapes
import Amvon.Design
import Amvon.Screens

/// Four corners to drag, or to move with the arrow keys. Their positions are offsets from the straight picture.
Item {
    id: root
    readonly property var corners: Setup.screens.target.corners || []
    readonly property var names: ["Top left", "Top right", "Bottom right", "Bottom left"]
    function at(i) { const c = corners[i]; return c ? Qt.point(c.x * width, c.y * height) : Qt.point(0, 0) }
    Shape {
        anchors.fill: parent; preferredRendererType: Shape.CurveRenderer
        ShapePath { strokeColor: DS.line3; strokeWidth: 1; fillColor: "transparent"; startX: root.at(3).x; startY: root.at(3).y; PathPolyline { path: [root.at(3), root.at(0), root.at(1), root.at(2), root.at(3)] } }
    }
    Repeater {
        model: 4
        Rectangle {
            id: knob
            required property int index
            readonly property point place: root.at(index)
            width: 14; height: 14; radius: 7; color: DS.ink; border.color: Qt.rgba(0, 0, 0, 0.5)
            Rectangle { visible: knob.activeFocus; anchors.centerIn: parent; width: 20; height: 20; radius: 10; color: "transparent"; border.color: DS.ink }
            x: Math.max(7, Math.min(root.width - 7, place.x)) - 7; y: Math.max(7, Math.min(root.height - 7, place.y)) - 7
            activeFocusOnTab: true
            Accessible.role: Accessible.Grip; Accessible.name: root.names[index] + " corner"
            function nudge(dx, dy, big) { const k = big ? 10 : 1, t = Setup.screens.target; Setup.screens.moveCorner(index, root.corners[index].x + dx * k / t.width, root.corners[index].y + dy * k / t.height) }
            Keys.onLeftPressed: e => nudge(-1, 0, e.modifiers & Qt.ShiftModifier)
            Keys.onRightPressed: e => nudge(1, 0, e.modifiers & Qt.ShiftModifier)
            Keys.onUpPressed: e => nudge(0, -1, e.modifiers & Qt.ShiftModifier)
            Keys.onDownPressed: e => nudge(0, 1, e.modifiers & Qt.ShiftModifier)
            MouseArea {
                anchors { fill: parent; margins: -8 }
                preventStealing: true; cursorShape: Qt.CrossCursor
                onPressed: knob.forceActiveFocus()
                onPositionChanged: m => { const p = mapToItem(root, m.x, m.y); Setup.screens.moveCorner(knob.index, p.x / Math.max(root.width, 1), p.y / Math.max(root.height, 1)) }
            }
        }
    }
}
