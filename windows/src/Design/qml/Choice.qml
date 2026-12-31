import QtQuick

/// One of several values. `Choice { label: "Format"; items: [{ value: 0, title: "Short" }, …]; value: page.format; onPicked: v => page.format = v }`
/// `items` may also be `[value, "Title"]` pairs or plain words. A dash stands there when the chosen things differ (`value` undefined).
MenuButton {
    id: root
    property var items: []
    property var value
    signal picked(var value)
    function valueOf(i) { return Array.isArray(i) ? i[0] : i !== null && typeof i === "object" ? i.value : i }
    function titleOf(i) { return Array.isArray(i) ? i[1] : i !== null && typeof i === "object" ? i.title : String(i) }
    readonly property string shown: { for (const i of items) if (valueOf(i) === value) return titleOf(i); return "" }
    text: shown
    placeholder: value === undefined ? "–" : "Choose…"
    entries: () => items.map((i, n) => ({ id: n, title: titleOf(i), checked: valueOf(i) === value }))
    onChosen: n => picked(valueOf(items[n]))
}
