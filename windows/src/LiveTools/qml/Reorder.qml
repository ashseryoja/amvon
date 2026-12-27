import QtQuick
import Amvon.Design

/// Lets entries be dragged into a new order: put one into every delegate, over its parts. The line shows where the entry will land.
Item {
    id: root
    /// Only entries of the same kind can be dropped here.
    property string kind
    property string key
    /// False where things only can be dropped.
    property bool movable: true
    property bool upright: false
    readonly property bool dragging: grip.active
    signal dropped(string key)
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
    DropArea { id: area; anchors.fill: parent; keys: [root.kind]; onDropped: d => { if (d.source !== root) root.dropped(d.source.key) } }
    Rectangle {
        visible: area.containsDrag && area.drag.source !== root
        x: root.upright ? -5 : 0; y: root.upright ? 0 : -3
        width: root.upright ? 2 : parent.width; height: root.upright ? parent.height : 2
        radius: 1; color: DS.ink
    }
}
