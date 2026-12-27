import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render

/// Slides about to be made. The rows have {slide, group, words}.
GridView {
    id: root
    property real minimum: 180
    readonly property real gap: DS.space.l
    readonly property real room: width - 2 * gap
    readonly property int columns: Math.max(1, Math.floor((room + gap) / (minimum + gap)))
    leftMargin: gap; rightMargin: 0; topMargin: gap; bottomMargin: 0
    cellWidth: Math.floor((room + gap) / columns); cellHeight: Math.round((cellWidth - gap) * 9 / 16) + 24 + gap
    clip: true; boundsBehavior: Flickable.StopAtBounds; reuseItems: true
    ScrollBar.vertical: SlimScrollBar {}
    WheelScroll { flickable: root }
    delegate: Item {
        id: cell
        required property int index
        required property var slide
        required property string group
        required property string words
        width: root.cellWidth; height: root.cellHeight
        Accessible.role: Accessible.ListItem; Accessible.name: "Slide " + (index + 1) + ", " + words
        Card {
            width: parent.width - root.gap; height: parent.height - root.gap
            Rectangle { id: ground; width: parent.width; height: parent.height - 24; topLeftRadius: DS.radius.m; topRightRadius: DS.radius.m; color: DS.bg }
            SlideThumbnail { anchors.fill: ground; slide: cell.slide; radius: DS.radius.m }
            RowLayout {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: DS.space.m; rightMargin: DS.space.m }
                height: 24; spacing: DS.space.s
                Text { text: cell.index + 1; font: DS.caption; color: DS.ink3 }
                Text { Layout.fillWidth: true; text: cell.group; font: DS.caption; color: DS.ink2; elide: Text.ElideRight }
            }
        }
    }
}
