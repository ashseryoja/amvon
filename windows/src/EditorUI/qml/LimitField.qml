import QtQuick
import Amvon.Design

/// A size that may be left open: an empty field takes the limit away.
NumberField {
    id: root
    property bool isOptional: true
    /// A number, or nothing.
    property var limit
    signal limited(var value)
    value: limit === undefined || limit === null ? undefined : limit
    from: 1; to: 2000
    onChanged: v => limited(v)
    function finish() { const v = read(); if (isNaN(v)) { if (isOptional && text.trim() === "") { if (value !== undefined) limited(NaN) } else text = show(value) } else if (show(value) !== text) put(v) }
}
