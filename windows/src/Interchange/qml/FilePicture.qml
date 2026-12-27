import QtQuick
import Amvon.Design

/// A small picture of a file, from the system. `symbol` stands in for it.
Rectangle {
    id: root
    property string path
    property string symbol
    implicitWidth: 64; implicitHeight: 36
    radius: DS.radius.s / 2; color: DS.well; clip: true
    Accessible.ignored: true
    Symbol { anchors.centerIn: parent; visible: picture.status !== Image.Ready; name: root.symbol; size: 14; color: DS.ink4 }
    Image { id: picture; anchors.fill: parent; source: root.path ? "image://interchange-file/" + encodeURIComponent(root.path) : ""; asynchronous: true; cache: false; fillMode: Image.PreserveAspectCrop; sourceSize: Qt.size(128, 72) }
}
