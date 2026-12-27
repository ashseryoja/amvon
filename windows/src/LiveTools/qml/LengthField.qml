import QtQuick
import Amvon.LiveTools

/// A length in seconds: 5:00, 1:30:00, 90s or 5m.
ParsedField {
    placeholderText: "5:00"
    write: v => Tools.lengthText(v)
    read: s => Tools.parseLength(s)
}
