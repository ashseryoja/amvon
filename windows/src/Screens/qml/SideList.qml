import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// The list beside an editor. Arrows choose, Delete removes, rows are dragged into another order, the menu key and right clicks open the menu. The model has the role `row` with {id, name, selected}.
ColumnLayout {
    id: root
    property string title
    property alias model: view.model
    /// Which list of `Setup` it is, also the name of its menu: look, layout or mask.
    property string list
    /// What stands at the end of a row; it finds the row's values in `parent.row`.
    property Component trailing
    default property alias actions: header.actions
    signal picked(string id)
    /// Up from the first row.
    signal passedTop()
    readonly property bool hasFocus: view.activeFocus
    function take() { view.forceActiveFocus() }
    spacing: 0
    PanelHeader { id: header; title: root.title }
    ListView {
        id: view
        Layout.fillWidth: true; Layout.fillHeight: true
        leftMargin: 0
        spacing: 2; clip: true
        bottomMargin: DS.space.m
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        Accessible.role: Accessible.List; Accessible.name: root.title
        keyNavigationEnabled: false
        ScrollBar.vertical: SlimScrollBar {}
        WheelScroll { flickable: view }
        function chosen() { for (let i = 0; i < count; ++i) if (model.at(i).selected) return i; return -1 }
        function step(by) { const i = Math.max(0, Math.min(count - 1, chosen() + by)); if (count > 0) { root.picked(model.at(i).id); positionViewAtIndex(i, ListView.Contain) } }
        footer: Item { width: view.width; height: 24; Reorder { kind: root.list; movable: false; onDropped: id => Setup.move(root.list, id, "") } }
        Keys.onUpPressed: { if (chosen() === 0) root.passedTop(); else step(-1) }
        Keys.onDownPressed: step(1)
        Keys.onDeletePressed: { const i = chosen(); if (i >= 0) Setup.remove(root.list, model.at(i).id) }
        Keys.onMenuPressed: { const i = chosen(); if (i >= 0) menu.at(model.at(i).id) }
        delegate: Item {
            id: item
            required property var row
            width: ListView.view.width; height: DS.height.row
            Reorder { kind: root.list; key: item.row.id; rows: root.model; onDropped: (id, before) => Setup.move(root.list, id, before) }
            ListRow {
                anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.m }
                text: item.row.name; selected: item.row.selected
                Accessible.role: Accessible.ListItem; Accessible.name: item.row.name; Accessible.selected: selected
                onClicked: { view.forceActiveFocus(); root.picked(item.row.id) }
                TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.at(item.row.id) }
                Loader { property var row: item.row; active: root.trailing !== null; sourceComponent: root.trailing; Layout.alignment: Qt.AlignVCenter }
                Rectangle { parent: item; visible: view.activeFocus && item.row.selected; anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.m } radius: DS.radius.s; color: "transparent"; border.color: DS.line3 }
            }
        }
    }
    SetupMenu { id: menu; name: root.list }
}
