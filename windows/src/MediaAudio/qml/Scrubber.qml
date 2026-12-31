import QtQuick
import Amvon.Design
import Amvon.MediaAudio

/// Position in a file with markers and in and out points. Dragging moves the picture along.
Item {
    id: root
    property string label: "Position"
    property real position
    property real length
    property real from: 0
    property real to: length
    /// Times, and what the tips on them say.
    property var markers: []
    property var names: []
    property color tint: DS.ink
    signal seek(real to)
    implicitHeight: 22
    activeFocusOnTab: true
    Accessible.role: Accessible.Slider
    Accessible.name: label
    Accessible.description: Media.passed(position)
    Accessible.onIncreaseAction: seek(position + 5)
    Accessible.onDecreaseAction: seek(position - 5)
    Keys.onRightPressed: seek(position + 5)
    Keys.onLeftPressed: seek(position - 5)
    Keys.onPressed: e => BinKeys.pass(e, root)
    readonly property bool takesKeys: activeFocus && !Media.passes
    property real dragged: -1
    readonly property real whole: Math.max(length, 0.01)
    readonly property real shown: dragged >= 0 ? dragged : position
    // The whole length reaches the rounded ends of the bar; the handle stops half its width before them.
    readonly property real head: from <= 0.01 ? 0 : at(from)
    readonly property real tail: to >= whole - 0.01 ? width : at(to)
    function at(t) { return 5 + Math.max(1, width - 10) * Math.min(1, Math.max(0, t / whole)) }
    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 4; radius: 2; color: DS.raised }
    Rectangle { anchors.verticalCenter: parent.verticalCenter; x: root.head; width: Math.max(0, root.tail - root.head); height: 4; radius: 2; color: DS.line2 }
    Rectangle { anchors.verticalCenter: parent.verticalCenter; x: root.head; width: Math.max(0, root.at(root.shown) - root.head); height: 4; radius: 2; color: root.tint }
    Repeater {
        model: root.markers
        Rectangle { required property real modelData; required property int index; anchors.verticalCenter: parent.verticalCenter; x: root.at(modelData) - 1; width: 2; height: 11; radius: 1; color: DS.warn; HoverHandler { id: over } Tip { text: root.names[index] || Media.passed(modelData); shown: over.hovered } }
    }
    Rectangle { anchors.verticalCenter: parent.verticalCenter; x: root.at(root.shown) - 5; width: 10; height: 10; radius: 5; color: DS.ink; border.color: DS.line3; border.width: root.activeFocus ? 2 : 0 }
    Timer { id: settle; interval: 150; onTriggered: root.dragged = -1 }
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        function go(x) { settle.stop(); root.dragged = Math.min(root.whole, Math.max(0, (x - 5) / Math.max(1, root.width - 10) * root.whole)); root.seek(root.dragged) }
        onPressed: m => go(m.x)
        onPositionChanged: m => go(m.x)
        onReleased: settle.restart()
        onCanceled: root.dragged = -1
    }
}
