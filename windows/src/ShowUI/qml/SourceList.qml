import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// Libraries and playlists.
Item {
    id: root
    /// What is held goes into this row, or it lands beside that one.
    property int aim: -1
    property int beside: -1
    property bool after: false
    SideListView {
        id: list
        anchors.fill: parent
        model: Show.library.sources
        onOpened: row => Show.library.clickSource(row)
        onMenuWanted: row => menu.of("source", row)
        onRemoveWanted: row => Show.library.removeSource(row)
        Accessible.name: "Libraries and playlists"
        delegate: Item {
            id: row
            required property int index
            required property string kind
            required property string name
            required property string symbol
            required property string detail
            required property bool picked
            required property bool inset
            readonly property bool isHead: kind === "head"
            readonly property bool isHint: kind === "hint"
            width: ListView.view.width - 2 * DS.space.s
            height: isHead ? (index > 0 ? 36 : 28) : isHint ? words.implicitHeight + 6 : DS.height.row
            Item {
                visible: row.isHead; anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: DS.space.m; rightMargin: DS.space.xs } height: 28
                Text { anchors.verticalCenter: parent.verticalCenter; text: row.name; font: DS.caption; color: DS.ink3; Accessible.role: Accessible.Heading }
                Loader { active: row.isHead; anchors { right: parent.right; verticalCenter: parent.verticalCenter } sourceComponent: ShowChoice { look: "icon"; size: 28; symbol: "plus"; label: "Add to " + row.name.toLowerCase(); name: row.name === "Libraries" ? "addLibrary" : "addPlaylist" } }
            }
            Text { id: words; visible: row.isHint; x: DS.space.m; width: parent.width - 2 * DS.space.m; text: row.isHint ? row.name : ""; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
            SideRowItem {
                visible: !row.isHead && !row.isHint
                anchors.fill: parent; anchors.leftMargin: row.inset ? DS.space.l : 0
                selected: row.picked; aimed: root.aim === row.index; canDrag: row.kind === "playlist"
                view: list; current: row.ListView.isCurrentItem; words: title
                Accessible.name: row.name
                onClicked: Show.library.clickSource(row.index)
                onMenuWanted: menu.of("source", row.index)
                onDragged: from => Show.library.drop.dragSource(row.index, from)
                Symbol { id: sign; anchors.verticalCenter: parent.verticalCenter; x: row.kind === "folder" ? 1 : 0; name: row.symbol; size: row.kind === "folder" ? 12 : 16; color: row.kind === "folder" ? DS.ink2 : DS.ink3 }
                Text { id: title; x: row.kind === "folder" ? 14 + DS.space.s : 16 + DS.space.m; width: Math.max(0, count.x - x - DS.space.s); anchors.verticalCenter: parent.verticalCenter; text: row.name; font: DS.body; color: row.picked ? DS.ink : DS.ink2; elide: Text.ElideRight }
                Text { id: count; anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: row.detail; font: DS.caption; color: DS.ink3 }
            }
            Rectangle { visible: root.beside === row.index; x: row.inset ? DS.space.l : 0; y: root.after ? row.height : -2; width: row.width - x; height: 2; radius: 1; color: DS.ink }
        }
    }
    DropZone {
        anchors.fill: parent
        takes: ["things", "playlist", "entries"]
        scrolls: list
        function isBehind(r, y) { const i = list.itemAtIndex(r); return !!i && y + list.contentY > i.y + i.height / 2 }
        onHeld: (x, y, kind) => { const r = list.rowAt(x, y), how = Show.library.drop.takes(r, kind); root.after = isBehind(r, y); root.aim = how === 1 ? r : -1; root.beside = how === 2 ? r : -1 }
        onLeaving: { root.aim = -1; root.beside = -1 }
        onDropped: (x, y, kind, copying) => { const r = list.rowAt(x, y); Show.library.drop.dropOnSource(r, isBehind(r, y), copying) }
    }
    MenuTree { id: menu }
}
