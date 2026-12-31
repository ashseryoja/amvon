import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// Objects of the slide, front first.
Item {
    id: root
    property var editor: null
    ObjectList { id: objects; editor: root.editor }
    RowLayout {
        id: head
        x: DS.space.xl; height: 30; spacing: DS.space.m
        SectionLabel { text: "Objects" }
        Text { text: list.count; font: DS.caption; color: DS.ink4 }
    }
    Text { visible: list.count === 0; anchors.centerIn: list; text: "Nothing on this slide yet."; font: DS.small; color: DS.ink3 }
    ListView {
        id: list
        anchors { top: head.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: DS.space.m; rightMargin: DS.space.m }
        clip: true; spacing: 1; boundsBehavior: Flickable.StopAtBounds; bottomMargin: DS.space.s; interactive: true
        model: objects.rows
        ScrollBar.vertical: SlimScrollBar {}
        WheelScroll { flickable: list }
        footer: Item { width: list.width; height: DS.space.l; Reorder { kind: "object"; movable: false; onDropped: k => objects.move(k, "") } }
        delegate: ListRow {
            id: row
            required property int index
            required property string key
            required property string title
            required property string symbol
            required property bool isHidden
            required property bool isLocked
            required property bool isOutside
            required property bool isSelected
            width: ListView.view.width
            selected: isSelected
            Accessible.name: title + (isLocked ? ", locked" : "") + (isHidden ? ", hidden" : "")
            onClicked: objects.click(key)
            TapHandler { parent: row; acceptedButtons: Qt.RightButton; onTapped: menu.show(objects.menu(row.key)) }
            Symbol { name: row.symbol; size: 14; color: DS.ink3 }
            Text { Layout.fillWidth: true; text: row.title; font: DS.body; color: row.inkColor; opacity: row.isHidden ? 0.4 : 1; elide: Text.ElideRight }
            Symbol { visible: row.isOutside; name: "rectangle.portrait.and.arrow.right"; size: 13; color: DS.warn; Accessible.role: Accessible.Graphic; Accessible.name: "Outside the slide"; HoverHandler { id: out } Tip { text: "Outside the slide, so nobody sees it"; shown: out.hovered } }
            RowLayout {
                spacing: 0
                IconButton { visible: row.isLocked || row.hovered; size: 24; symbol: row.isLocked ? "lock.fill" : "lock.open"; label: row.isLocked ? "Unlock" : "Lock"; onClicked: objects.toggleLock(row.key) }
                IconButton { visible: row.isHidden || row.hovered; size: 24; symbol: row.isHidden ? "eye.slash" : "eye"; label: row.isHidden ? "Show" : "Hide"; onClicked: objects.toggleHidden(row.key) }
            }
            Reorder { parent: row; kind: "object"; key: row.key; rows: objects.rows; onDropped: (k, before) => objects.move(k, before) }
        }
        ListMenu { id: menu; onChosen: id => objects.choose(id) }
    }
}
