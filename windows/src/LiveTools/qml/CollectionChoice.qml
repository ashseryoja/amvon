import QtQuick
import Amvon.Design

/// Which collection an entry is in, with room for a new one.
Select {
    id: root
    property string collection
    property var known: []
    required property Questions questions
    signal taken(string collection)
    readonly property string fresh: "\u0000"
    Accessible.description: "Collection"
    items: known.map(k => ({ value: k, title: k })).concat([{ value: fresh, title: "New collection…" }])
    value: collection
    onPicked: v => { if (v === fresh) questions.name("New collection", "Create", "", n => root.taken(n)); else root.taken(v) }
}
