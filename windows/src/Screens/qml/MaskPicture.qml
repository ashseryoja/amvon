import QtQuick
import QtQuick.Shapes
import Amvon.Design
import Amvon.Render

/// A mask over a striped stand-in for the picture behind it.
Item {
    id: root
    property var slide
    Rectangle { anchors.fill: parent; radius: DS.radius.s; color: DS.ink4 }
    Shape {
        anchors.fill: parent; clip: true
        ShapePath {
            strokeColor: DS.line3; strokeWidth: 4; fillColor: "transparent"
            PathMultiline { paths: { const l = []; for (let x = -root.height; x < root.width; x += 14) l.push([Qt.point(x, root.height), Qt.point(x + root.height, 0)]); return l } }
        }
    }
    SlideThumbnail { anchors.fill: parent; slide: root.slide }
}
