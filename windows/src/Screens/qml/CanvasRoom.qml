import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A canvas as large as the room allows, in its own proportions, with a line of controls right below it.
Item {
    id: root
    property size canvas: Qt.size(1920, 1080)
    default property alias content: field.data
    property alias below: line.data
    readonly property real k: Math.max(0.001, Math.min(width / Math.max(1, canvas.width), (height - DS.height.control - DS.space.m) / Math.max(1, canvas.height)))
    Item { id: field; width: Math.round(root.canvas.width * root.k); height: Math.round(root.canvas.height * root.k) }
    RowLayout { id: line; y: field.height + DS.space.m; width: parent.width; height: DS.height.control }
}
