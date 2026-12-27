import QtQuick
import Amvon.Design
import Amvon.ShowUI

/// A row of the sidebar: hover, selection, press, right click and drag. What it shows comes from outside.
Item {
    id: root
    property bool selected: false
    /// Something is held over it that it would take.
    property bool aimed: false
    property bool canDrag: true
    property alias hovered: area.containsMouse
    default property alias parts: inside.data
    signal clicked(int modifiers)
    signal menuWanted()
    signal dragged(Item from)
    implicitHeight: DS.height.row
    Accessible.role: Accessible.ListItem
    Accessible.selected: selected
    Accessible.onPressAction: clicked(0)
    Rectangle { anchors.fill: parent; radius: DS.radius.s; color: root.selected ? DS.selected : area.containsMouse ? DS.hover : "transparent"; border.color: DS.line3; border.width: root.aimed || (root.ListView.isCurrentItem && root.ListView.view.activeFocus) ? 1 : 0 }
    Item { id: inside; anchors.fill: parent; anchors.leftMargin: DS.space.m; anchors.rightMargin: DS.space.m }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property point start
        property bool idle: true
        onPressed: m => { start = Qt.point(m.x, m.y); preventStealing = m.source === Qt.MouseEventNotSynthesized; idle = !preventStealing || !root.canDrag || m.button !== Qt.LeftButton }
        onPositionChanged: m => { if (idle || !pressed || Math.abs(m.x - start.x) + Math.abs(m.y - start.y) < Application.styleHints.startDragDistance) return; idle = true; root.dragged(area) }
        onClicked: m => { if (m.button === Qt.RightButton) root.menuWanted(); else root.clicked(m.modifiers) }
        onDoubleClicked: m => { if (m.button === Qt.LeftButton) root.clicked(m.modifiers) }
    }
}
