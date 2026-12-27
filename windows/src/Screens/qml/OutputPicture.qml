import QtQuick
import Amvon.Render

/// What one output shows, small.
Item {
    id: root
    property string screen
    property int output
    clip: true
    OutputView { anchors.fill: parent; screenID: root.screen }
}
