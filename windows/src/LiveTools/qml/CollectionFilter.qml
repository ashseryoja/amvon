import QtQuick
import Amvon.Design

/// Shows one collection only, or all of them.
Select {
    property var names: []
    Accessible.description: "Collection"
    items: [{ value: "", title: "All collections" }].concat(names.map(n => ({ value: n, title: n })))
}
