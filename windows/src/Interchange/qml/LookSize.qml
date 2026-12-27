import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// The size of a text: fixed, or filling its box between two limits. `fit`: {fills, size, smallest, largest, isEven, shown, fits}; `taken` gives what changed, null takes a limit away.
ColumnLayout {
    id: root
    property var fit: ({})
    signal taken(var change)
    readonly property real least: 10
    readonly property real most: 300
    readonly property bool fills: root.fit.fills === true
    readonly property bool hasLow: typeof root.fit.smallest === "number"
    readonly property bool hasHigh: typeof root.fit.largest === "number"
    Layout.fillWidth: true
    spacing: DS.space.s
    Segments { items: [{ value: false, title: "Fixed size" }, { value: true, title: "Fill the box" }]; value: root.fills; onPicked: v => root.taken({ fills: v }) }
    RowLayout {
        visible: root.fills; spacing: DS.space.s
        component Limit: NumberBox {
            id: limit
            property string caption
            property string label
            property real size: NaN
            signal taken(var v)
            Layout.fillWidth: true; Layout.preferredWidth: 1; implicitWidth: 40
            leftPadding: words.implicitWidth + 2 * DS.space.m; rightPadding: isNaN(size) ? DS.space.m : 28; horizontalAlignment: Text.AlignRight
            Accessible.name: label; optional: true; placeholderText: "No limit"; from: 1; to: 2000; decimals: 1; value: size; onChanged: v => limit.taken(isNaN(v) ? null : v)
            Text { id: words; x: DS.space.m; anchors.verticalCenter: parent.verticalCenter; text: limit.caption; font: DS.small; color: DS.ink3 }
            IconButton { visible: !isNaN(limit.size); anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter } symbol: "xmark.circle.fill"; label: "No limit"; tint: DS.ink3; size: 22; focusPolicy: Qt.NoFocus; onClicked: limit.taken(null) }
        }
        Limit { caption: "Min"; label: "Smallest size"; size: root.hasLow ? root.fit.smallest : NaN; onTaken: v => root.taken({ smallest: v }) }
        Limit { caption: "Max"; label: "Biggest size"; size: root.hasHigh ? root.fit.largest : NaN; onTaken: v => root.taken({ largest: v }) }
    }
    RowLayout {
        visible: !root.fills; spacing: DS.space.m
        SlimSlider { Layout.fillWidth: true; label: "Text size"; from: root.least; to: root.most; value: Math.max(root.least, Math.min(root.most, root.fit.size || 0)); onMoved: root.taken({ size: Math.round(value) }) }
        NumberBox { implicitWidth: 64; Accessible.name: "Text size"; from: 1; to: 2000; decimals: 1; value: root.fit.isEven === false ? NaN : root.fit.size || 0; placeholderText: "–"; onChanged: v => root.taken({ size: v }) }
    }
    // Both limits on one line. A handle at its end of the line means no limit there.
    Item {
        id: line
        visible: root.fills; Layout.fillWidth: true; implicitHeight: 18
        readonly property real w: Math.max(1, width - 12)
        readonly property real low: root.hasLow ? place(root.fit.smallest) : 0
        readonly property real high: root.hasHigh ? place(root.fit.largest) : 1
        function place(v) { return Math.max(0, Math.min(1, (v - root.least) / (root.most - root.least))) }
        function size(t) { return Math.round(root.least + Math.max(0, Math.min(1, t)) * (root.most - root.least)) }
        Rectangle { y: 7.5; width: parent.width; height: 3; radius: 1.5; color: DS.line2 }
        Rectangle { y: 7.5; x: 6 + line.low * line.w; width: Math.max(0, line.high - line.low) * line.w; height: 3; radius: 1.5; color: DS.ink }
        Repeater {
            model: 2
            Rectangle {
                required property int index
                readonly property bool open: index ? !root.hasHigh : !root.hasLow
                x: (index ? line.high : line.low) * line.w; y: 3; width: 12; height: 12; radius: 6; color: open ? DS.bg : DS.ink; border.color: DS.ink; border.width: 1.5
                Accessible.name: index ? "Biggest size" : "Smallest size"
            }
        }
        MouseArea {
            property bool big
            anchors.fill: parent; preventStealing: true
            function at(x) { const v = line.size((x - 6) / line.w); if (big) root.taken({ largest: v >= root.most ? null : v }); else root.taken({ smallest: v <= root.least ? null : v }) }
            onPressed: m => { const t = (m.x - 6) / line.w, a = Math.abs(t - line.low), z = Math.abs(t - line.high); big = z < a || z === a && t > line.high; at(m.x) }
            onPositionChanged: m => at(m.x)
        }
    }
    RowLayout { visible: root.fit.fits === false; spacing: DS.space.s; Symbol { name: "exclamationmark.triangle"; size: 13; color: DS.warn } Text { text: "The text does not fit its box"; font: DS.small; color: DS.warn } }
    Text { visible: root.fit.fits !== false && root.fills && root.fit.shown > 0; text: "Now " + Math.round(root.fit.shown || 0); font: DS.small; color: DS.ink3; HoverHandler { id: over } Tip { text: "The size of the letters on this slide"; shown: over.hovered } }
}
