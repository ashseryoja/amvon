import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// The list beside an editor. Arrows choose, Delete asks to delete, the menu key and right clicks open `rowMenu`. The model has the role `row` with {id, name, selected}.
ColumnLayout {
    id: root
    property string title
    property alias model: list.model
    property string rowMenu
    /// What stands at the end of a row; it finds the row's values in `parent.row`.
    property Component trailing
    default property alias actions: header.actions
    signal picked(string id)
    signal removed(string id, string name)
    /// Up from the first row.
    signal passedTop()
    readonly property bool hasFocus: list.activeFocus
    function take() { list.forceActiveFocus() }
    spacing: 0
    PanelHeader { id: header; title: root.title }
    ListView {
        id: list
        Layout.fillWidth: true; Layout.fillHeight: true
        leftMargin: 0
        spacing: 2; clip: true
        bottomMargin: DS.space.m
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        Accessible.role: Accessible.List; Accessible.name: root.title
        keyNavigationEnabled: false
        ScrollBar.vertical: SlimScrollBar {}
        WheelScroll { flickable: list }
        function chosen() { for (let i = 0; i < count; ++i) if (model.at(i).selected) return i; return -1 }
        function step(by) { const i = Math.max(0, Math.min(count - 1, chosen() + by)); if (count > 0) { root.picked(model.at(i).id); positionViewAtIndex(i, ListView.Contain) } }
        Keys.onUpPressed: { if (chosen() === 0) root.passedTop(); else step(-1) }
        Keys.onDownPressed: step(1)
        Keys.onDeletePressed: { const i = chosen(); if (i >= 0) root.removed(model.at(i).id, model.at(i).name) }
        Keys.onMenuPressed: { const i = chosen(); if (i >= 0) menu.here(model.at(i).id) }
        delegate: Item {
            id: item
            required property var row
            width: ListView.view.width; height: DS.height.row
            ListRow {
                anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.m }
                text: item.row.name; selected: item.row.selected
                Accessible.role: Accessible.ListItem; Accessible.name: item.row.name; Accessible.selected: selected
                onClicked: { list.forceActiveFocus(); root.picked(item.row.id) }
                TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.here(item.row.id) }
                Loader { property var row: item.row; active: root.trailing !== null; sourceComponent: root.trailing; Layout.alignment: Qt.AlignVCenter }
                Rectangle { parent: item; visible: list.activeFocus && item.row.selected; anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.m } radius: DS.radius.s; color: "transparent"; border.color: DS.line3 }
            }
        }
    }
    ChoiceMenu { id: menu; name: root.rowMenu }
}
