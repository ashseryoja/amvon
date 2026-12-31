import QtQuick
import Amvon.Design

/// Shows one collection only, or all of them.
Choice {
    property var names: []
    label: "Collection"
    items: [{ value: "", title: "All collections" }].concat(names.map(n => ({ value: n, title: n })))
}
