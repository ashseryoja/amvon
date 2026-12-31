import QtQuick
import QtQuick.Shapes
import Amvon.Design

/// The lines a dragged box holds on to, and quietly the centre of the slide, so that one sees where it is. It lies over the picture of the slide, as large as that.
Item {
    id: root
    property size canvas: Qt.size(1920, 1080)
    /// {x: […], y: […]} in points of the slide; null: nothing is being dragged.
    property var lines: null
    visible: lines !== null
    component Dashes: Shape {
        id: dashes
        property bool upright: false
        opacity: 0.45
        ShapePath { strokeColor: DS.guide; strokeWidth: 1; fillColor: "transparent"; strokeStyle: ShapePath.DashLine; dashPattern: [4, 4]; startX: 0.5; startY: 0.5; PathLine { x: dashes.upright ? 0.5 : dashes.width; y: dashes.upright ? dashes.height : 0.5 } }
    }
    Dashes { x: Math.round(root.width / 2) - 0.5; width: 1; height: root.height; upright: true }
    Dashes { y: Math.round(root.height / 2) - 0.5; width: root.width; height: 1 }
    Repeater { model: root.lines ? root.lines.x : 0; Rectangle { required property real modelData; x: Math.max(0, Math.min(root.width - 1, Math.round(modelData / root.canvas.width * root.width - 0.5))); width: 1; height: root.height; color: DS.guide } }
    Repeater { model: root.lines ? root.lines.y : 0; Rectangle { required property real modelData; y: Math.max(0, Math.min(root.height - 1, Math.round(modelData / root.canvas.height * root.height - 0.5))); height: 1; width: root.width; color: DS.guide } }
}
