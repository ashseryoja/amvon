import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// The size of a text, the same wherever text is edited: fixed, or filling its box between two limits that may both be left open.
/// `TextFitFields { fit: page.fit; onTaken: c => page.setFit(c) }` with `textfit::map` and `textfit::take` (`Fields.h`) on the other side.
ColumnLayout {
    id: root
    /// {fills, size, isEven, smallest, largest, shown, fits}. A limit that is open is null, missing or NaN. Nothing at all when several texts differ.
    property var fit: null
    /// {fills}, {size}, {smallest} or {largest}: what changed. null takes a limit away. To be done to every text that is selected.
    signal taken(var change)
    readonly property bool known: fit !== null && fit !== undefined && fit.fills !== undefined
    readonly property bool fills: known && fit.fills === true
    readonly property var smallest: known ? number(fit.smallest) : null
    readonly property var largest: known ? number(fit.largest) : null
    function number(v) { return typeof v === "number" && !isNaN(v) ? v : null }
    spacing: DS.space.s

    Segments { items: [{ value: false, title: "Fixed size" }, { value: true, title: "Fill the box" }]; value: root.known ? root.fills : undefined; onPicked: v => root.taken({ fills: v }) }
    RowLayout {
        visible: root.fills; spacing: DS.space.s
        Limit { caption: "Min"; label: "Smallest size"; limit: root.smallest; onTaken: v => root.taken({ smallest: v }) }
        Limit { caption: "Max"; label: "Biggest size"; limit: root.largest; onTaken: v => root.taken({ largest: v }) }
    }
    // Both limits on one line. A handle at its end of the line means no limit there.
    Item {
        id: line
        readonly property real least: 10
        readonly property real most: 300
        readonly property real room: Math.max(1, width - 12)
        readonly property real low: root.smallest === null ? 0 : place(root.smallest)
        readonly property real high: root.largest === null ? 1 : place(root.largest)
        function place(v) { return Math.max(0, Math.min(1, (v - least) / (most - least))) }
        function put(isLargest, v) {
            v = Math.round(Math.max(least, Math.min(most, v)))
            const next = isLargest ? (v >= most ? null : v) : (v <= least ? null : v)
            if (next !== (isLargest ? root.largest : root.smallest)) root.taken(isLargest ? { largest: next } : { smallest: next })
        }
        visible: root.fills; Layout.fillWidth: true; implicitWidth: 120; implicitHeight: 18
        Rectangle { y: 7.5; width: parent.width; height: 3; radius: 1.5; color: DS.line2 }
        Rectangle { y: 7.5; x: 6 + line.low * line.room; width: Math.max(0, line.high - line.low) * line.room; height: 3; color: DS.ink }
        Handle { label: "Smallest size" }
        Handle { label: "Biggest size"; isLargest: true }
        MouseArea {
            id: hand
            property bool isLargest
            anchors.fill: parent; preventStealing: true
            function at(x) { line.put(isLargest, line.least + Math.max(0, Math.min(1, (x - 6) / line.room)) * (line.most - line.least)) }
            // The nearer handle; where both lie, the one that can go there.
            onPressed: m => { const t = (m.x - 6) / line.room, a = Math.abs(t - line.low), z = Math.abs(t - line.high); isLargest = z < a || z === a && t > line.high; at(m.x) }
            onPositionChanged: m => at(m.x)
        }
    }
    RowLayout {
        visible: !root.fills; spacing: DS.space.m
        SlimSlider { Layout.fillWidth: true; label: "Text size"; from: line.least; to: line.most; value: Math.max(line.least, Math.min(line.most, root.known ? root.fit.size : line.least)); onMoved: root.taken({ size: Math.round(value) }) }
        Limit { Layout.fillWidth: false; Layout.preferredWidth: 104; caption: "Size"; label: "Text size"; isOptional: false; limit: root.known && root.fit.isEven !== false ? root.number(root.fit.size) : null; onTaken: v => { if (v !== null) root.taken({ size: v }) } }
    }
    RowLayout {
        visible: root.known && root.fit.fits === false; spacing: DS.space.s
        Symbol { name: "exclamationmark.triangle"; size: 13; color: DS.warn }
        Text { Layout.fillWidth: true; text: "The text does not fit its box"; font: DS.small; color: DS.warn; elide: Text.ElideRight }
    }
    Text {
        visible: root.fills && root.fit.fits !== false && root.fit.shown > 0
        text: visible ? "Now " + Math.round(root.fit.shown) : ""; font: DS.small; color: DS.ink3
        HoverHandler { id: over }
        Tip { text: "The size of the letters on this slide"; shown: over.hovered }
    }

    component Handle: Rectangle {
        id: knob
        property string label
        property bool isLargest: false
        readonly property var limit: isLargest ? root.largest : root.smallest
        function by(d) { line.put(isLargest, (limit === null ? (isLargest ? line.most : line.least) : limit) + d) }
        x: (isLargest ? line.high : line.low) * line.room; y: 3; width: 12; height: 12; radius: 6
        color: limit === null ? DS.bg : DS.ink; border.color: DS.ink; border.width: 1.5
        scale: hand.pressed && hand.isLargest === isLargest ? 1.2 : 1
        activeFocusOnTab: true
        Accessible.role: Accessible.Slider
        Accessible.name: label + ": " + (limit === null ? "no limit" : Math.round(limit))
        Accessible.onIncreaseAction: by(5)
        Accessible.onDecreaseAction: by(-5)
        Keys.onLeftPressed: by(-5)
        Keys.onRightPressed: by(5)
        Rectangle { visible: knob.activeFocus; anchors.centerIn: parent; width: 18; height: 18; radius: 9; color: "transparent"; border.color: DS.line3 }
    }
    /// A size that may be left open. Taken over on Enter or when the field is left; ↑ and ↓ change it by one, with Shift by ten.
    component Limit: NumberBox {
        id: field
        property string caption
        property string label
        property var limit: null
        property bool isOptional: true
        readonly property bool clears: isOptional && limit !== null
        signal taken(var v)
        Layout.fillWidth: true; Layout.preferredWidth: 1; implicitWidth: 40
        from: 1; to: 2000; decimals: 1; optional: isOptional
        value: limit === null ? NaN : limit
        onChanged: v => field.taken(isNaN(v) ? null : v)
        placeholderText: isOptional ? "No limit" : "–"
        horizontalAlignment: TextInput.AlignRight
        leftPadding: words.implicitWidth + 2 * DS.space.m - 2; rightPadding: clears ? 28 : DS.space.m
        Accessible.name: label
        Text { id: words; x: DS.space.m; anchors.verticalCenter: parent.verticalCenter; text: field.caption; font: DS.small; color: DS.ink3 }
        IconButton { visible: field.clears; anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter } symbol: "xmark.circle.fill"; label: "No limit"; tint: DS.ink3; size: 22; focusPolicy: Qt.NoFocus; onClicked: field.taken(null) }
    }
}
