import QtQuick
import QtQuick.Shapes
import Amvon.Design
import Amvon.Render
import Amvon.Interchange

/// The two boxes of the look over a verse as people will see it.
Card {
    id: root
    readonly property var look: Bible.look
    readonly property real k: width / Math.max(1, look.canvas.width)
    live: look.live
    Rectangle { anchors.fill: parent; radius: DS.radius.m; color: DS.bg }
    SlideThumbnail { anchors.fill: parent; slide: root.look.sample; radius: DS.radius.m; Accessible.role: Accessible.Graphic; Accessible.name: "How the verse will look" }
    HoverHandler { id: over }
    Tip { text: "Drag a box to move it, or its corner to change the size"; shown: over.hovered && !root.busy }
    property bool busy: false
    Item {
        anchors.fill: parent; clip: true
        Repeater {
            model: root.look.boxes.length
            Item {
                id: box
                required property int index
                readonly property var o: root.look.boxes[index] || { part: -1, title: "", x: 0, y: 0, width: 0, height: 0, rotation: 0 }
                readonly property bool on: o.part === root.look.part
                x: o.x * root.k; y: o.y * root.k; width: Math.max(4, o.width * root.k); height: Math.max(4, o.height * root.k); rotation: o.rotation
                Accessible.role: Accessible.Button; Accessible.name: o.title; Accessible.selected: on; Accessible.onPressAction: root.look.part = o.part
                Shape {
                    visible: !box.on; anchors.fill: parent
                    ShapePath { strokeColor: DS.line2; strokeWidth: 1; fillColor: "transparent"; strokeStyle: ShapePath.DashLine; dashPattern: [3, 3]; startX: 0.5; startY: 0.5; PathLine { x: box.width - 0.5; y: 0.5 } PathLine { x: box.width - 0.5; y: box.height - 0.5 } PathLine { x: 0.5; y: box.height - 0.5 } PathLine { x: 0.5; y: 0.5 } }
                }
                Rectangle { anchors.fill: parent; visible: box.on; color: "transparent"; border.color: DS.ink; border.width: 1.5 }
                Grab { part: box.o.part }
            }
        }
    }
    // The handle lies over everything, also outside of the picture.
    Rectangle {
        readonly property var o: root.look.boxes.find(b => b.part === root.look.part) || null
        visible: o !== null
        x: visible ? Math.min(root.width, (o.x + o.width) * root.k) - 6 : 0; y: visible ? Math.min(root.height, (o.y + o.height) * root.k) - 6 : 0
        width: 11; height: 11; radius: 5.5; color: DS.ink
        Accessible.name: "Resize"
        Grab { anchors.margins: -5; part: root.look.part; resizes: true; cursorShape: Qt.SizeFDiagCursor }
    }
    /// A drag tells how far it went from where it began, so nothing adds up along the way.
    component Grab: MouseArea {
        property int part
        property bool resizes: false
        property point start
        property var from
        property bool moving: false
        anchors.fill: parent; preventStealing: true
        onPressed: m => { root.look.part = part; start = mapToItem(root, m.x, m.y); from = root.look.boxes.find(b => b.part === part) }
        onPositionChanged: m => { const p = mapToItem(root, m.x, m.y), x = p.x - start.x, y = p.y - start.y; if (moving || Math.abs(x) + Math.abs(y) > 2) { moving = root.busy = true; root.look.drag(part, from, x / root.k, y / root.k, resizes) } }
        onReleased: moving = root.busy = false
        onCanceled: moving = root.busy = false
    }
}
