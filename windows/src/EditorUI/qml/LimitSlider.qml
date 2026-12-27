import QtQuick
import Amvon.Design

/// Both limits on one line. A handle at its end of the line means no limit there.
Item {
    id: root
    property var smallest
    property var largest
    readonly property real bottom: 10
    readonly property real top: 300
    /// `limit`: a size, or NaN for none.
    signal moved(bool isLargest, real limit)
    readonly property bool hasLow: smallest !== undefined && smallest !== null
    readonly property bool hasHigh: largest !== undefined && largest !== null
    readonly property real low: hasLow ? place(smallest) : 0
    readonly property real high: hasHigh ? place(largest) : 1
    function place(v) { return Math.max(0, Math.min(1, (v - bottom) / (top - bottom))) }
    function sizeAt(t, isLargest) { const v = Math.round(bottom + Math.max(0, Math.min(1, t)) * (top - bottom)); return isLargest ? (v >= top ? NaN : v) : (v <= bottom ? NaN : v) }
    implicitHeight: 18
    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 3; radius: 1.5; color: DS.line2 }
    Rectangle { anchors.verticalCenter: parent.verticalCenter; x: 6 + root.low * (root.width - 12); width: Math.max(0, root.high - root.low) * (root.width - 12); height: 3; color: DS.ink }
    component Knob: Rectangle {
        property bool isLargest
        property bool has
        anchors.verticalCenter: parent.verticalCenter
        x: (isLargest ? root.high : root.low) * (root.width - 12)
        width: 12; height: 12; radius: 6; color: has ? DS.ink : DS.bg; border.color: DS.ink; border.width: activeFocus ? 2.5 : 1.5
        scale: area.pressed && area.big === isLargest ? 1.2 : 1
        activeFocusOnTab: true
        Accessible.role: Accessible.Slider
        Accessible.name: isLargest ? "Biggest size" : "Smallest size"
        Accessible.description: has ? String(Math.round(isLargest ? root.largest : root.smallest)) : "No limit"
        function by(d) { const v = (has ? (isLargest ? root.largest : root.smallest) : isLargest ? root.top : root.bottom) + d; root.moved(isLargest, isLargest ? (v >= root.top ? NaN : v) : (v <= root.bottom ? NaN : v)) }
        Keys.onLeftPressed: by(-5)
        Keys.onRightPressed: by(5)
    }
    Knob { isLargest: false; has: root.hasLow }
    Knob { isLargest: true; has: root.hasHigh }
    MouseArea {
        id: area
        anchors.fill: parent; preventStealing: true
        property bool big
        function go(m) { root.moved(big, root.sizeAt((m.x - 6) / (width - 12), big)) }
        onPressed: m => { const t = (m.x - 6) / (width - 12), a = Math.abs(t - root.low), z = Math.abs(t - root.high); big = z < a || z === a && t > root.high; go(m) }
        onPositionChanged: m => go(m)
    }
}
