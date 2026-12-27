import QtQuick

/// Lets a row of a ReorderList be dragged: `ReorderDrag { on: row }`. It belongs to the row itself: a part with a handler of its own would keep clicks from the row.
DragHandler {
    required property Item on
    readonly property ListView list: on.ListView.view
    parent: on
    target: null
    xAxis.enabled: false
    onCentroidChanged: if (active) list.drag(on, centroid.position.y)
    onActiveChanged: if (!active) list.drop()
}
