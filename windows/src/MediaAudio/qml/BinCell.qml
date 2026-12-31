import QtQuick
import Amvon.Design
import Amvon.MediaAudio

/// The mouse of an item in a list: click, right click, drag.
MouseArea {
    id: root
    property bool idle: true
    property point start
    /// The current entry of a list has the keyboard in its place.
    readonly property bool takesKeys: activeFocus && !Media.passes
    signal picked(int modifiers)
    signal menuWanted()
    signal dragged(Item from)
    hoverEnabled: true
    acceptedButtons: Qt.LeftButton | Qt.RightButton
    Accessible.role: Accessible.ListItem
    Accessible.onPressAction: picked(0)
    onPressed: m => { start = Qt.point(m.x, m.y); preventStealing = m.source === Qt.MouseEventNotSynthesized; idle = !preventStealing || m.button !== Qt.LeftButton }
    onPositionChanged: m => { if (idle || !pressed || Math.abs(m.x - start.x) + Math.abs(m.y - start.y) < Application.styleHints.startDragDistance) return; idle = true; dragged(root) }
    onClicked: m => { if (m.button === Qt.RightButton) menuWanted(); else picked(m.modifiers) }
}
