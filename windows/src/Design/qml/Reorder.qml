import QtQuick

/// Lets entries be dragged into a new order: put one into every delegate, over its parts. The line shows where the entry will land: before or after the one under the pointer, by its halves.
/// `Reorder { kind: "macro"; key: row.key; rows: page.macros; onDropped: (key, before) => page.move(key, before) }`: `before` is empty for the end.
Item {
    id: root
    /// Only entries of the same kind can be dropped here.
    property string kind
    property string key
    /// The `RowList` the entries come from. Without one things land before the entry; in the footer of a list, at the end.
    property var rows: null
    /// False where things only can be dropped.
    property bool movable: true
    /// Entries stand beside each other.
    property bool upright: false
    readonly property bool dragging: grip.active
    /// The lower or right half: after this entry.
    readonly property bool isAfter: rows !== null && (upright ? area.drag.x > width / 2 : area.drag.y > height / 2)
    signal dropped(string key, string before)
    function land(from) {
        const at = rows ? rows.indexOf(key) + (isAfter ? 1 : 0) : -1, was = rows ? rows.indexOf(from) : -1
        if (at >= 0 && was >= 0 && (at === was || at === was + 1)) return // where it was
        dropped(from, at < 0 ? key : at < rows.count ? rows.keyAt(at) : "")
    }
    anchors.fill: parent
    // It belongs to the entry, not to this layer: an item with handlers of its own keeps presses from what lies under it.
    DragHandler {
        id: grip
        parent: root.parent
        enabled: root.movable
        target: null
        cursorShape: active ? Qt.ClosedHandCursor : undefined
        onActiveChanged: { if (active) ghost.Drag.start(); else ghost.Drag.drop() }
    }
    Item {
        id: ghost
        x: grip.centroid.position.x; y: grip.centroid.position.y; width: 1; height: 1
        Drag.keys: [root.kind]
        Drag.source: root
    }
    DropArea { id: area; anchors.fill: parent; keys: [root.kind]; onDropped: d => { if (d.source !== root) root.land(d.source.key) } }
    Rectangle {
        visible: area.containsDrag && area.drag.source !== root
        x: !root.upright ? 0 : root.isAfter ? parent.width + 3 : -5; y: root.upright ? 0 : root.isAfter ? parent.height + 1 : -3
        width: root.upright ? 2 : parent.width; height: root.upright ? parent.height : 2
        radius: 1; color: DS.ink
    }
}
