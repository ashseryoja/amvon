import QtQuick
import Amvon.Render

/// What one output shows, small: `part` of the picture of the screen, from 0 to 1.
Item {
    id: root
    property string screen
    property int output
    property rect part: Qt.rect(0, 0, 1, 1)
    clip: true
    OutputView { x: -root.part.x * width; y: -root.part.y * height; width: root.width / Math.max(root.part.width, 0.01); height: root.height / Math.max(root.part.height, 0.01); screenID: root.screen }
}
