import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

/// A scrolling column for settings and inspectors. Children get the width of the column.
Flickable {
    id: root
    default property alias content: column.data
    property real spacing: DS.space.l
    property real inset: DS.space.xl
    contentWidth: width; contentHeight: column.implicitHeight + 2 * inset
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: SlimScrollBar {}
    WheelScroll { flickable: root }
    ColumnLayout { id: column; x: root.inset; y: root.inset; width: root.width - 2 * root.inset; spacing: root.spacing }
}
