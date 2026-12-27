import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Buttons at the bottom of a page.
Item {
    default property alias content: line.data
    implicitHeight: 52
    Layout.fillWidth: true
    Hairline { width: parent.width }
    RowLayout { id: line; anchors { fill: parent; topMargin: 1; leftMargin: DS.space.l; rightMargin: DS.space.l } spacing: DS.space.m }
}
