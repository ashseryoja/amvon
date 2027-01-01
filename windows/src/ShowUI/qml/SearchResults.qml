import QtQuick
import Amvon.Design
import Amvon.ShowUI

/// Songs and slides with the words that are searched.
Item {
    id: root
    function takeKeys() { if (list.count) { list.currentIndex = 0; list.forceActiveFocus(Qt.TabFocusReason) } }
    EmptyState { anchors.fill: parent; visible: list.count === 0; symbol: "magnifyingglass"; title: Show.library.search.isIndexing ? "Reading songs" : "Nothing found"; hint: Show.library.search.isIndexing ? "Results appear as soon as the words are read." : "Try fewer words." }
    SideListView {
        id: list
        anchors.fill: parent
        visible: count > 0
        model: Show.library.search.rows
        onOpened: row => Show.library.clickFound(row)
        onMenuWanted: row => menu.of("hit", row)
        Accessible.name: "Search results"
        header: Item { width: 100; height: 28; Text { x: DS.space.m; anchors.verticalCenter: parent.verticalCenter; text: list.count + " found"; font: DS.caption; color: DS.ink3 } }
        delegate: SideRowItem {
            id: row
            required property int index
            required property string name
            required property string symbol
            required property string detail
            required property bool open
            width: ListView.view.width - 2 * DS.space.s; height: detail ? 43 : DS.height.row
            selected: open
            Accessible.name: [name, symbol, detail].filter(s => s).join(", ")
            words: line.truncated ? line : title
            onClicked: Show.library.clickFound(index)
            onMenuWanted: menu.of("hit", index)
            onDragged: from => Show.library.drop.dragFound(index, from)
            Column {
                anchors.verticalCenter: parent.verticalCenter; width: parent.width; spacing: 2
                Item {
                    width: parent.width; height: title.implicitHeight
                    Text { id: title; width: place.x - DS.space.s; text: row.name; font: DS.body; color: DS.ink; elide: Text.ElideRight }
                    Text { id: place; anchors { right: parent.right; baseline: title.baseline } text: row.symbol; font: DS.caption; color: DS.ink3 }
                }
                Text { id: line; visible: row.detail !== ""; width: parent.width; text: row.detail; font: DS.small; color: DS.ink3; elide: Text.ElideRight; textFormat: Text.PlainText }
            }
        }
    }
    MenuTree { id: menu }
}
