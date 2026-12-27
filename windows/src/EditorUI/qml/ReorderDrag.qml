import QtQuick

/// Lets a row of a ReorderList be dragged.
DragHandler {
    required property var list
    required property Item row
    target: null
    xAxis.enabled: false
    onCentroidChanged: if (active) list.drag(row, centroid.position.y)
    onActiveChanged: if (!active) list.drop()
}
