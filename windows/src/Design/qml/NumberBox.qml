import QtQuick
import QtQuick.Controls.Basic

/// A number: type it, step it with ↑ and ↓ (Shift: ten steps) or the small arrows, or drag its caption. A dash stands there when the chosen things differ.
/// `NumberBox { label: "Width"; value: model.width; from: 1; unit: "s"; onChanged: v => model.width = v }`. With `optional` it may be empty: then `changed(NaN)` comes.
Entry {
    id: root
    /// Undefined, null or NaN: they differ, or nothing is set.
    property var value: 0
    property real from: -1000000
    property real to: 1000000
    property real step: 1
    property int decimals: 0
    property string unit
    /// A word inside the field, before the number.
    property string caption
    property bool optional: false
    /// Every letter counts, not only the end of typing: for pages that show at once what is typed.
    property bool atOnce: false
    readonly property bool isKnown: typeof value === "number" && !isNaN(value)
    readonly property bool clears: optional && isKnown
    signal changed(real value)

    function write(v) { return String(Number(v.toFixed(decimals))) }
    /// “5”, “5,5”, “ 5 s”. NaN when there is no number.
    function read(s) { const t = s.replace(/,/g, ".").replace(/−/g, "-").replace(/^[^0-9.+-]+|[^0-9.]+$/g, ""); return t === "" ? NaN : Number(t) }
    function fitted(v) { return Number(Math.max(from, Math.min(to, v)).toFixed(decimals)) }
    function put(v) { const n = fitted(v); if (!isKnown || Math.abs(value - n) > 1e-9) changed(n) }

    shown: isKnown ? write(value) : ""
    take: s => {
        if (optional && s.trim() === "") { if (isKnown) changed(NaN); return "" }
        const v = read(s)
        if (s === shown || isNaN(v)) return shown
        put(v); return write(fitted(v))
    }
    typed: s => { if (!atOnce) return; const v = read(s); if (!isNaN(v) && v >= from && v <= to) put(v) }
    stepped: (s, by) => {
        const v = read(s), start = isNaN(v) ? isKnown ? value : NaN : v
        if (isNaN(start)) return null
        const n = fitted(start + by * step); put(n); return write(n)
    }
    implicitWidth: small ? 58 : 72
    placeholderText: optional ? "No limit" : "–"; placeholderTextColor: optional ? DS.ink4 : DS.ink
    leftPadding: (small ? 7 : DS.space.m) + (caption ? word.implicitWidth + 5 : 0)
    rightPadding: clears ? 28 : Math.max(small ? 7 : DS.space.m, ending.width + (small ? 9 : 12))
    tip: label === caption ? "" : unit ? label + ", " + unit : label

    Text { id: word; visible: root.caption !== ""; x: root.small ? 7 : DS.space.m; anchors.verticalCenter: parent.verticalCenter; text: root.caption; font: DS.small; color: DS.ink3 }
    MouseArea {
        enabled: root.caption !== "" && root.isKnown
        width: root.leftPadding; height: root.height; visible: root.caption !== ""
        cursorShape: Qt.SizeHorCursor; preventStealing: true
        property real start; property real was; property bool isMoving
        onPressed: m => { start = mapToGlobal(m.x, m.y).x; was = root.value; isMoving = false }
        onPositionChanged: m => { const d = mapToGlobal(m.x, m.y).x - start; if (!isMoving && Math.abs(d) < 2) return; isMoving = true; root.finish(); root.put(was + Math.round(d / 2) * root.step) }
        onClicked: if (!isMoving) root.begin()
    }
    // The unit; while the pointer is here, small arrows in its place.
    Item {
        id: ending
        readonly property bool steps: root.enabled && root.hovered && root.isKnown && root.width > 44
        visible: !root.clears
        anchors { right: parent.right; rightMargin: root.small ? 5 : 8; top: parent.top; bottom: parent.bottom }
        width: root.unit ? Math.max(9, units.implicitWidth) : steps && root.width > 60 ? 9 : 0
        Text { id: units; visible: root.unit !== "" && !ending.steps; anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: root.unit; font: DS.small; color: DS.ink4 }
        Column {
            visible: ending.steps && ending.width > 0
            anchors { right: parent.right; rightMargin: -3; verticalCenter: parent.verticalCenter }
            Arrow { symbol: "chevron.up"; by: 1 }
            Arrow { symbol: "chevron.down"; by: -1 }
        }
    }
    IconButton { visible: root.clears; anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter } symbol: "xmark.circle.fill"; label: root.placeholderText; tint: DS.ink3; size: 22; focusPolicy: Qt.NoFocus; onClicked: { root.finish(); root.changed(NaN) } }

    component Arrow: AbstractButton {
        id: arrow
        property string symbol
        property int by
        implicitWidth: 15; implicitHeight: 11
        focusPolicy: Qt.NoFocus; autoRepeat: true
        Accessible.ignored: true // ↑ and ↓ do the same
        onClicked: root.stepBy(by)
        contentItem: Item { Symbol { anchors.centerIn: parent; name: arrow.symbol; size: 9; color: arrow.hovered ? DS.ink : DS.ink2 } }
    }
}
