import QtQuick
import Amvon.Design

/// The number of a display, shown on it for a moment.
Rectangle {
    id: root
    property int number
    property string name
    property string detail
    width: 340; height: 210
    color: DS.panel
    border.color: DS.line2
    Column {
        anchors.centerIn: parent
        width: parent.width - 2 * DS.space.xl
        spacing: DS.space.xs
        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.number; font: DS.display(84); color: DS.ink }
        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.name; font: DS.text(17, Font.Medium); color: DS.ink; elide: Text.ElideRight }
        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.detail; font: DS.body; color: DS.ink3 }
    }
}
