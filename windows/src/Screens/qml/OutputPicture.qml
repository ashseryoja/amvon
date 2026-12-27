import QtQuick
import Amvon.Design
import Amvon.Screens

/// What one output shows, small.
Item {
    id: root
    property string screen
    property int output
    SurfacePreview { anchors.fill: parent; screen: root.screen; output: root.output; radius: DS.radius.s - 1 }
}
