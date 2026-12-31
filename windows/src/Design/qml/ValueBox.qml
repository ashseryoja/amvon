import QtQuick

/// Any other value that is typed: a time, a list of bytes, a rate. What cannot be read gets a red edge and goes back to what it was.
/// `ValueBox { label: "Start"; value: item.start; write: v => page.time(v); read: s => page.seconds(s); onTaken: v => item.start = v }`: `read` answers undefined, null or NaN for what it does not understand.
Entry {
    id: root
    property var value
    property var write: v => v === undefined || v === null ? "" : String(v)
    property var read: s => s
    /// (value, by) => the value after a step.
    property var step: null
    /// Every letter counts, not only the end of typing: for forms with a button at the end.
    property bool atOnce: false
    signal taken(var value)
    function understood(s) { const v = read(s); return v === undefined || v === null || typeof v === "number" && isNaN(v) ? undefined : v }
    implicitWidth: 90
    shown: write(value)
    take: s => { isWrong = false; const v = understood(s); if (s === shown || v === undefined) return shown; if (v !== value) taken(v); return write(v) }
    typed: s => { const v = understood(s); isWrong = s !== "" && v === undefined; if (atOnce && v !== undefined && v !== value) taken(v) }
    stepped: step === null ? null : (s, by) => { const v = understood(s), n = step(v === undefined ? value : v, by); if (n !== value) taken(n); return write(n) }
}
