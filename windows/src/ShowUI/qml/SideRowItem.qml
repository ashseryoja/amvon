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
    /// The keyboard stands on it.
    property bool current: ListView.isCurrentItem
    property SideListView view: ListView.view
    /// The name in it, told in full where the row has no room for it.
    property Text words: null
    property alias hovered: area.containsMouse
    default property alias parts: inside.data
    signal clicked(int modifiers)
    signal menuWanted()
    signal dragged(Item from)
    implicitHeight: DS.height.row
    Accessible.role: Accessible.ListItem
    Accessible.selected: selected
    Accessible.onPressAction: clicked(0)
    Rectangle { anchors.fill: parent; radius: DS.radius.s; color: root.selected ? DS.selected : area.containsMouse ? DS.hover : "transparent"; border.color: DS.line3; border.width: root.aimed || (root.current && root.view && root.view.activeFocus) ? 1 : 0 }
    Item { id: inside; anchors.fill: parent; anchors.leftMargin: DS.space.m; anchors.rightMargin: DS.space.m }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property point start
        property bool idle: true
        onContainsMouseChanged: if (root.view) root.view.explain(root, containsMouse && root.words && root.words.truncated ? root.words.text : "")
        onPressed: m => { start = Qt.point(m.x, m.y); preventStealing = m.source === Qt.MouseEventNotSynthesized; idle = !preventStealing || !root.canDrag || m.button !== Qt.LeftButton }
        onPositionChanged: m => { if (idle || !pressed || Math.abs(m.x - start.x) + Math.abs(m.y - start.y) < Application.styleHints.startDragDistance) return; idle = true; if (root.view) root.view.explain(root, ""); root.dragged(area) }
        onClicked: m => { if (m.button === Qt.RightButton) root.menuWanted(); else root.clicked(m.modifiers) }
        onDoubleClicked: m => { if (m.button === Qt.LeftButton) root.clicked(m.modifiers) }
    }
}
