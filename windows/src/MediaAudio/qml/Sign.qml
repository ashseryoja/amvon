import QtQuick
import Amvon.Design

/// A small round mark on a picture.
Rectangle {
    id: root
    property string symbol
    property string label
    property color ink: DS.ink
    property alias hovered: over.hovered
    implicitWidth: 18; implicitHeight: 18; radius: 9
    color: Qt.rgba(0, 0, 0, 0.6)
    Accessible.role: Accessible.StaticText; Accessible.name: label
    Symbol { anchors.centerIn: parent; name: root.symbol; size: 11; color: root.ink }
    HoverHandler { id: over }
    Tip { text: root.label; shown: over.hovered }
}
