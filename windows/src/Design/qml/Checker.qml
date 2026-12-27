import QtQuick
/// The chequered ground under see-through colours and pictures.
Rectangle {
    color: "#3a3a3a"; clip: true
    Image { anchors.fill: parent; source: "image://ground/checker"; fillMode: Image.Tile; smooth: false }
}
