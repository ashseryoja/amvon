import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// How big the words of a box are: one size, or as big as the box allows between two limits that may be left open.
/// `fit`: {fills, size, smallest, largest}, an open limit is NaN. `onPut: (field, value) => …` with the same names.
ColumnLayout {
    id: root
    property var fit: ({})
    readonly property real lowest: 10
    readonly property real highest: 300
    signal put(string field, var value)
    spacing: DS.space.s
    Segments { Layout.fillWidth: true; items: [{ value: false, title: "Fixed size" }, { value: true, title: "Fill the box" }]; value: !!root.fit.fills; onPicked: v => root.put("fills", v) }
    component Limit: RowLayout {
        id: limit
        property string caption
        property string label
        property string field
        spacing: DS.space.s; Layout.fillWidth: true
        Text { text: limit.caption; font: DS.small; color: DS.ink3 }
        Num { Layout.fillWidth: true; label: limit.label; from: 1; to: 2000; decimals: 1; optional: true; placeholderText: "No limit"; value: root.fit[limit.field] === undefined ? NaN : root.fit[limit.field]; onChanged: v => root.put(limit.field, v) }
    }
    RowLayout {
        visible: !!root.fit.fills; Layout.fillWidth: true; spacing: DS.space.m
        Limit { caption: "Min"; label: "Smallest size"; field: "smallest" }
        Limit { caption: "Max"; label: "Biggest size"; field: "largest" }
    }
    // Both limits on one line. A handle at its end of the line means no limit there.
    Item {
        id: line
        readonly property real low: isNaN(root.fit.smallest) ? 0 : place(root.fit.smallest)
        readonly property real high: isNaN(root.fit.largest) ? 1 : place(root.fit.largest)
        function place(v) { return Math.max(0, Math.min(1, (v - root.lowest) / (root.highest - root.lowest))) }
        function set(big, v) { v = Math.round(v); root.put(big ? "largest" : "smallest", big ? (v >= root.highest ? NaN : Math.max(root.lowest, v)) : (v <= root.lowest ? NaN : Math.min(root.highest, v))) }
        visible: !!root.fit.fills; Layout.fillWidth: true; implicitHeight: 18
        Rectangle { y: 7.5; width: parent.width; height: 3; radius: 1.5; color: DS.line2 }
        Rectangle { x: 6 + line.low * (line.width - 12); y: 7.5; width: Math.max(0, line.high - line.low) * (line.width - 12); height: 3; radius: 1.5; color: DS.ink }
        Repeater {
            model: [false, true]
            Rectangle {
                id: knob
                required property bool modelData
                readonly property real value: { const v = modelData ? root.fit.largest : root.fit.smallest; return v === undefined ? NaN : v }
                x: (modelData ? line.high : line.low) * (line.width - 12); y: 3; width: 12; height: 12; radius: 6
                color: isNaN(value) ? DS.bg : DS.ink; border.color: DS.ink; border.width: 1.5
                Rectangle { visible: knob.activeFocus; anchors.centerIn: parent; width: 18; height: 18; radius: 9; color: "transparent"; border.color: DS.line3 }
                scale: grip.grabbed === modelData ? 1.2 : 1
                activeFocusOnTab: true
                Accessible.role: Accessible.Slider; Accessible.name: (modelData ? "Biggest size: " : "Smallest size: ") + (isNaN(value) ? "no limit" : value)
                function step(by) { line.set(modelData, (isNaN(value) ? (modelData ? root.highest : root.lowest) : value) + by) }
                Keys.onLeftPressed: step(-5)
                Keys.onRightPressed: step(5)
            }
        }
        MouseArea {
            id: grip
            property var grabbed: null
            anchors.fill: parent; preventStealing: true
            function at(x) {
                const t = Math.max(0, Math.min(1, (x - 6) / Math.max(1, line.width - 12)))
                if (grabbed === null) grabbed = Math.abs(t - line.high) < Math.abs(t - line.low) || (Math.abs(t - line.high) === Math.abs(t - line.low) && t > line.high)
                line.set(grabbed, root.lowest + t * (root.highest - root.lowest))
            }
            onPressed: m => at(m.x)
            onPositionChanged: m => at(m.x)
            onReleased: grabbed = null
            onCanceled: grabbed = null
        }
    }
    RowLayout {
        visible: !root.fit.fills; Layout.fillWidth: true; spacing: DS.space.m
        SlimSlider { Layout.fillWidth: true; label: "Text size"; from: root.lowest; to: root.highest; value: Math.max(root.lowest, Math.min(root.highest, root.fit.size || root.lowest)); onMoved: root.put("size", Math.round(value)) }
        Text { text: "Size"; font: DS.small; color: DS.ink3 }
        Num { implicitWidth: 60; label: "Text size"; from: 1; to: 2000; decimals: 1; value: root.fit.size || 0; onChanged: v => root.put("size", v) }
    }
}
