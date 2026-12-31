import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// Libraries and playlists.
Item {
    id: root
    property int aim: -1
    SideListView {
        id: list
        anchors.fill: parent
        model: Show.library.sources
        onOpened: row => Show.library.clickSource(row)
        onMenuWanted: row => menu.of("source", row)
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
                Accessible.name: row.name
                onClicked: Show.library.clickSource(row.index)
                onMenuWanted: menu.of("source", row.index)
                onDragged: from => Show.library.dragSource(row.index, from)
                Symbol { id: sign; anchors.verticalCenter: parent.verticalCenter; x: row.kind === "folder" ? 1 : 0; name: row.symbol; size: row.kind === "folder" ? 12 : 16; color: row.kind === "folder" ? DS.ink2 : DS.ink3 }
                Text { x: row.kind === "folder" ? 14 + DS.space.s : 16 + DS.space.m; width: Math.max(0, count.x - x - DS.space.s); anchors.verticalCenter: parent.verticalCenter; text: row.name; font: DS.body; color: row.picked ? DS.ink : DS.ink2; elide: Text.ElideRight }
                Text { id: count; anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: row.detail; font: DS.caption; color: DS.ink3 }
            }
        }
    }
    DropZone {
        anchors.fill: parent
        takes: ["things", "playlist"]
        scrolls: list
        onHeld: (x, y, kind) => { const r = list.rowAt(x, y); root.aim = Show.library.takes(r, kind) ? r : -1 }
        onLeaving: root.aim = -1
        onDropped: (x, y) => Show.library.dropOnSource(list.rowAt(x, y))
    }
    MenuTree { id: menu }
}
