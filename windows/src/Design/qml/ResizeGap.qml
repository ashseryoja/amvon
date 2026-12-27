import QtQuick

/// The gap between two panels, which can be dragged to resize one of them. `onDragged: width = value`
Item {
    id: root
    property real value
    property real from: 0
    property real to: 1000
    property bool vertical: true
    /// The panel being sized is after the gap.
    property bool inverted: false
    signal dragged(real value)
    implicitWidth: 8; implicitHeight: 8
    Rectangle { anchors.centerIn: parent; width: root.vertical ? 2 : 36; height: root.vertical ? 36 : 2; radius: 1; color: DS.line3; opacity: area.containsMouse || area.pressed ? 1 : 0; Behavior on opacity { NumberAnimation { duration: DS.quick } } }
    MouseArea {
        id: area
        anchors.fill: parent; hoverEnabled: true; preventStealing: true
        cursorShape: root.vertical ? Qt.SplitHCursor : Qt.SplitVCursor
        property real start; property real origin
        function where(m) { const p = mapToGlobal(m.x, m.y); return root.vertical ? p.x : p.y }
        onPressed: m => { start = where(m); origin = root.value }
        onPositionChanged: m => { if (pressed) root.dragged(Math.max(root.from, Math.min(root.to, origin + (where(m) - start) * (root.inverted ? -1 : 1)))) }
    }
}
