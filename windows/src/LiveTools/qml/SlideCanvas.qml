import QtQuick
import Amvon.Design
import Amvon.Render
import Amvon.LiveTools

/// A slide as the audience sees it, with boxes that can be moved and resized.
Card {
    id: root
    required property SlideEdit edit
    live: edit.isLive
    implicitHeight: Math.round(width * edit.proportion)
    readonly property real k: width / Math.max(1, edit.canvas.width)
    /// Where a drag leaves an object, in whole points of the slide. Edges and the centre of the screen pull a little.
    function snap(v, length, full) { for (const p of [0, (full - length) / 2, full - length]) if (Math.abs(p - v) < full * 0.01) return p; return v }
    TapHandler { onTapped: root.edit.selected = "" }
    SlidePicture { anchors.fill: parent; bottomLeftRadius: root.radius; bottomRightRadius: root.radius; slide: root.edit.slide }
    Item {
        anchors.fill: parent; clip: true
        Repeater {
            model: root.edit.objects.length
            Item {
                id: box
                required property int index
                readonly property var o: root.edit.objects[index] || { value: "", title: "", x: 0, y: 0, width: 0, height: 0, rotation: 0 }
                readonly property bool on: o.value === root.edit.selected
                x: o.x * root.k; y: o.y * root.k; width: Math.max(4, o.width * root.k); height: Math.max(4, o.height * root.k); rotation: o.rotation
                Accessible.role: Accessible.Button; Accessible.name: o.title; Accessible.onPressAction: root.edit.selected = o.value
                Canvas {
                    anchors.fill: parent; visible: !box.on
                    onPaint: { const c = getContext("2d"); c.reset(); c.strokeStyle = DS.line2; c.setLineDash([3, 3]); c.strokeRect(0.5, 0.5, width - 1, height - 1) }
                }
                Rectangle { anchors.fill: parent; visible: box.on; color: "transparent"; border.color: DS.ink; border.width: 1.5 }
                TapHandler { onTapped: root.edit.selected = box.o.value }
                DragHandler {
                    id: moving
                    property var from
                    target: null; dragThreshold: 2; cursorShape: active ? Qt.ClosedHandCursor : undefined
                    onActiveChanged: if (active) from = box.o
                    onActiveTranslationChanged: if (active && from) root.edit.moveObject(from.value, Math.round(root.snap(from.x + activeTranslation.x / root.k, from.width, root.edit.canvas.width)), Math.round(root.snap(from.y + activeTranslation.y / root.k, from.height, root.edit.canvas.height)), from.width, from.height)
                }
            }
        }
    }
    // The handle lies over everything, also outside of the slide.
    Rectangle {
        readonly property var o: root.edit.selected !== "" ? root.edit.objects[root.edit.index] : null
        visible: o !== null && o !== undefined
        x: visible ? Math.min(root.width, (o.x + o.width) * root.k) - 6 : 0; y: visible ? Math.min(root.height, (o.y + o.height) * root.k) - 6 : 0
        width: 11; height: 11; radius: 5.5; color: DS.ink
        Accessible.name: "Resize"
        HoverHandler { cursorShape: Qt.SizeFDiagCursor }
        DragHandler {
            property var from
            target: null; dragThreshold: 1; margin: 6
            onActiveChanged: if (active) from = parent.o
            onActiveTranslationChanged: if (active && from) root.edit.moveObject(from.value, from.x, from.y, Math.round(Math.max(20, from.width + activeTranslation.x / root.k)), Math.round(Math.max(20, from.height + activeTranslation.y / root.k)))
        }
    }
}
