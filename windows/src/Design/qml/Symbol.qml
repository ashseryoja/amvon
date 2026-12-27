import QtQuick

/// One of our icons, by name: `Symbol { name: "trash"; size: 14; color: DS.ink2 }`. The drawings are in `src/Design/symbols`.
Item {
    id: root
    property string name
    property real size: 16
    property color color: DS.ink2
    implicitWidth: size
    implicitHeight: size
    Image {
        anchors.centerIn: parent
        width: root.size; height: root.size
        readonly property real pixels: Math.round(root.size * Screen.devicePixelRatio)
        sourceSize: Qt.size(pixels, pixels)
        source: root.name ? "image://symbol/" + root.name + "/" + root.color : ""
        smooth: false
    }
}
