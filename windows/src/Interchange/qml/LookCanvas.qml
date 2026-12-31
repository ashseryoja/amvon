import QtQuick
import Amvon.Design
import Amvon.Render
import Amvon.Interchange

/// The two boxes of the look over a verse as people will see it.
Card {
    id: root
    readonly property var look: Bible.look
    live: look.live
    Rectangle { anchors.fill: parent; radius: DS.radius.m; color: DS.bg }
    SlideThumbnail { anchors.fill: parent; slide: root.look.sample; radius: DS.radius.m; Accessible.role: Accessible.Graphic; Accessible.name: "How the verse will look" }
    BoxCanvas {
        id: canvas
        anchors.fill: parent
        label: "Boxes of the look"; canvas: root.look.canvas; boxes: root.look.boxes; selected: root.look.part; keepsOne: true
        onPicked: id => root.look.part = id
        onMoved: (id, f) => root.look.place(id, f)
    }
    HoverHandler { id: over }
    Tip { text: "Drag a box to move it, or a handle to change the size"; shown: over.hovered && !canvas.dragging }
}
