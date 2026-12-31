import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// Audience or stage: the switch, the button that adds a screen, and the screens. Arrows choose, Delete removes, rows are dragged into another order.
ColumnLayout {
    id: root
    property string title
    property bool isStage: false
    property bool on: false
    property var model
    signal toggled(bool on)
    /// To the screen that many places on, in the other group too; 0 gives the keys to the chosen one.
    signal step(int by)
    function remove(id) { Setup.remove("screen", id); step(0) }
    function take() { for (let i = 0; i < rows.count; ++i) { const r = rows.itemAt(i); if (r && r.selected) r.forceActiveFocus() } }
    spacing: 2
    Layout.fillWidth: true
    RowLayout {
        Layout.fillWidth: true; Layout.preferredHeight: 40; Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.m
        spacing: DS.space.m
        Toggle { id: knob; checked: root.on; onToggled: { root.toggled(checked); checked = Qt.binding(() => root.on) } Accessible.name: (root.on ? "Turn " : "Turn ") + root.title.toLowerCase() + (root.on ? " off" : " on"); Tip { text: knob.Accessible.name; shown: knob.hovered } }
        Text { text: root.title; font: DS.title; color: DS.ink; Accessible.role: Accessible.Heading }
        OnAirDot { visible: root.on }
        Item { Layout.fillWidth: true }
        IconMenu { symbol: "plus"; label: root.isStage ? "Add a stage screen" : "Add an audience screen"; name: "newScreen"; argument: root.isStage ? "stage" : "audience" }
    }
    Repeater {
        id: rows
        model: root.model
        ListRow {
            id: line
            required property var row
            implicitHeight: 40
            selected: row.selected
            Accessible.role: Accessible.ListItem; Accessible.name: row.name; Accessible.selected: selected
            onClicked: { forceActiveFocus(); Setup.screens.choose(row.id) }
            activeFocusOnTab: row.selected || activeFocus
            Keys.onUpPressed: root.step(-1)
            Keys.onDownPressed: root.step(1)
            Keys.onDeletePressed: root.remove(row.id)
            Keys.onMenuPressed: menu.at(row.id)
            TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.at(line.row.id) }
            Reorder { parent: line; kind: "screen-" + root.isStage; key: line.row.id; rows: root.model; onDropped: (id, before) => Setup.move("screen", id, before) }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 1
                Text { Layout.fillWidth: true; text: line.row.name; font: DS.body; color: line.inkColor; elide: Text.ElideRight }
                Text { Layout.fillWidth: true; text: line.row.detail; font: DS.caption; color: DS.ink3; elide: Text.ElideRight }
            }
            Text { visible: line.row.receivers > 0; text: line.row.receivers; font: DS.caption; color: DS.ink3; HoverHandler { id: many } Tip { text: "Received by " + line.row.receivers; shown: many.hovered } }
            OnAirDot { visible: line.row.onAir }
            Symbol { visible: !line.row.onAir && line.row.problem !== ""; name: "exclamationmark.circle"; size: 14; color: DS.ink3; HoverHandler { id: wrong } Tip { text: line.row.problem; shown: wrong.hovered } }
            Rectangle { parent: line; anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: DS.line3; visible: line.visualFocus }
        }
    }
    Text { visible: rows.count === 0; Layout.leftMargin: DS.space.m; Layout.preferredHeight: DS.height.row; verticalAlignment: Text.AlignVCenter; text: root.isStage ? "Helps the people on stage" : "Shows slides and media"; font: DS.small; color: DS.ink3 }
    SetupMenu { id: menu; name: "screen" }
}
