import QtQuick
import Amvon.Design

/// A list as tall as its rows that are put in order by dragging. `onMoved: (key, before) => …`: `before` is empty for the end.
/// Rows have a `key` and hold a `ReorderDrag`.
ListView {
    id: root
    signal moved(string key, string before)
    /// The row being dragged and the gap it would drop into.
    property int from: -1
    property int gap: -1
    implicitHeight: contentHeight
    interactive: contentHeight > height
    boundsBehavior: Flickable.StopAtBounds
    spacing: 2
    function drag(row, y) {
        const p = row.mapToItem(contentItem, 0, y).y, h = row.height + spacing
        from = row.index
        gap = Math.max(0, Math.min(count, Math.round(p / h)))
    }
    function drop() {
        const a = from, g = gap
        from = -1; gap = -1
        if (a >= 0 && g >= 0 && g !== a && g !== a + 1) moved(model.keyAt(a), model.keyAt(g))
    }
    Rectangle { parent: root.contentItem; visible: root.gap >= 0; z: 5; x: 4; width: root.width - 8; height: 2; radius: 1; color: DS.ink; y: root.gap * (DS.height.row + root.spacing) - 1.5 }
}
