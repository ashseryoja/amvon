import QtQuick
import Amvon.Design

/// The label of a slide. Long ones are cut, so that signs and keys keep their place.
Rectangle {
    id: root
    property string text
    property color dot: "transparent"
    property real longest: 120
    implicitWidth: words.x + words.width + 8; implicitHeight: 20
    radius: height / 2; color: DS.raised
    Rectangle { visible: root.dot.a > 0; x: 8; anchors.verticalCenter: parent.verticalCenter; width: 6; height: 6; radius: 3; color: root.dot }
    Text { id: words; x: root.dot.a > 0 ? 19 : 8; anchors.verticalCenter: parent.verticalCenter; text: root.text; font: DS.caption; color: DS.ink2; elide: Text.ElideRight; width: Math.max(0, Math.min(implicitWidth, root.longest - x - 8)) }
}
