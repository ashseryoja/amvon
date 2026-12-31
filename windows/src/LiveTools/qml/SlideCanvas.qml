import QtQuick
import Amvon.Design
import Amvon.Render
import Amvon.LiveTools

/// The slide of a prop or of the timer look as the audience sees it, with its objects as boxes.
Card {
    id: root
    required property SlideEdit edit
    live: edit.isLive
    implicitHeight: Math.round(width * edit.proportion)
    SlidePicture { anchors.fill: parent; bottomLeftRadius: root.radius; bottomRightRadius: root.radius; slide: root.edit.slide }
    BoxCanvas {
        anchors.fill: parent
        label: "Objects"; canvas: root.edit.canvas; boxes: root.edit.objects; selected: root.edit.selected; removable: !root.edit.isLook
        onPicked: id => root.edit.selected = id
        onMoved: (id, f) => root.edit.moveObject(id, f)
        onRemoved: root.edit.removeObject()
    }
}
