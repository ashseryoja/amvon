import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// What is in the chosen library or playlist.
Item {
    id: root
    readonly property bool isPlaylist: Show.library.kind === "playlist"
    readonly property bool isLibrary: Show.library.kind === "library"
    /// Where a drop would land: before this row, or behind the last one with the number of rows.
    property int target: -1
    /// The placeholder that what is held would fill.
    property int into: -1
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Item {
            visible: root.isPlaylist || root.isLibrary
            Layout.fillWidth: true; Layout.topMargin: DS.space.xs; implicitHeight: 28
            Text { anchors { left: parent.left; leftMargin: DS.space.l; right: parent.right; rightMargin: 40; verticalCenter: parent.verticalCenter } text: Show.library.heading; font: DS.caption; color: DS.ink3; elide: Text.ElideMiddle; Accessible.role: Accessible.Heading }
            ShowChoice { look: "icon"; visible: root.isPlaylist; anchors { right: parent.right; rightMargin: DS.space.s; verticalCenter: parent.verticalCenter } size: 28; symbol: "plus"; label: "Add to playlist"; name: "addToPlaylist" }
            IconButton { visible: root.isLibrary; anchors { right: parent.right; rightMargin: DS.space.s; verticalCenter: parent.verticalCenter } size: 28; symbol: "plus"; label: "New presentation"; onClicked: Show.library.libraries.newPresentation() }
        }
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            SideListView {
                id: list
                anchors.fill: parent
                model: Show.library.rows
                onOpened: row => Show.library.clickRow(row, 0)
                onMenuWanted: row => menu.of("row", row)
                onRemoveWanted: row => Show.library.removeRow(row)
                Accessible.name: Show.library.name
                delegate: SideRowItem {
                    id: row
                    required property int index
                    required property string kind
                    required property string name
                    required property string symbol
                    required property color color
                    required property bool picked
                    required property bool live
                    required property bool announced
                    required property bool announces
                    required property bool missing
                    readonly property bool isHeader: kind === "header"
                    readonly property bool isPlaceholder: kind === "placeholder"
                    width: ListView.view.width - 2 * DS.space.s; height: isHeader ? 28 : DS.height.row
                    selected: picked; aimed: root.into === index; words: title
                    Accessible.name: name + (missing ? ", missing" : live ? ", on air" : announced ? ", on air as an announcement" : "")
                    onClicked: modifiers => Show.library.clickRow(index, modifiers)
                    onMenuWanted: menu.of("row", index)
                    onDragged: from => Show.library.drop.dragRow(index, from)
                    Rectangle { visible: row.isHeader; anchors.verticalCenter: parent.verticalCenter; width: 3; height: 14; radius: 1.5; color: row.color }
                    Symbol { visible: root.isPlaylist && !row.isHeader; anchors.verticalCenter: parent.verticalCenter; name: row.isHeader ? "" : row.symbol; size: 16; color: row.missing ? DS.warn : DS.ink3 }
                    Text {
                        id: title
                        x: row.isHeader ? 3 + DS.space.s : root.isPlaylist ? 16 + DS.space.m : 0; width: Math.max(0, tail.x - x - (tail.width ? DS.space.s : 0)); anchors.verticalCenter: parent.verticalCenter
                        text: row.name; elide: root.isPlaylist ? Text.ElideRight : Text.ElideMiddle
                        font.family: DS.body.family; font.pixelSize: row.isHeader ? 11 : 13; font.weight: row.isHeader ? Font.Medium : Font.Normal; font.italic: row.isPlaceholder
                        color: row.isPlaceholder || row.missing ? DS.ink3 : row.selected && !row.isHeader ? DS.ink : DS.ink2
                    }
                    Row {
                        id: tail
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        spacing: DS.space.s
                        Text { visible: row.missing; text: "Missing"; font: DS.caption; color: DS.warn }
                        Loader { active: row.live || row.announced || row.announces; visible: active; anchors.verticalCenter: parent.verticalCenter; sourceComponent: AirMarks { live: row.live; announced: row.announced; announces: row.announces } }
                    }
                    Rectangle { visible: root.target === row.index || (root.target === list.count && row.index === list.count - 1); x: -DS.space.m; y: root.target === row.index ? -2 : row.height; width: row.width; height: 2; radius: 1; color: DS.ink }
                }
            }
            EmptyState {
                anchors.fill: parent; visible: root.isPlaylist && list.count === 0
                symbol: "text.badge.plus"; title: "Empty plan"; hint: "Drag presentations and media here."
                DSButton { kind: "outline"; text: "Add presentations"; onClicked: Show.library.addPresentations() }
            }
            EmptyState {
                anchors.fill: parent; visible: root.isLibrary && Show.library.isEmpty
                symbol: "music.note.list"; title: "Empty library"; hint: "Create a presentation, or put .pro files into this folder."
                DSButton { kind: "outline"; text: "New presentation"; onClicked: Show.library.libraries.newPresentation() }
            }
            EmptyState {
                anchors.fill: parent; visible: root.isLibrary && !Show.library.isEmpty && list.count === 0
                symbol: "magnifyingglass"; title: "Nothing found"; hint: "No name in “" + Show.library.name + "” contains “" + Show.library.filter + "”."
                DSButton { kind: "outline"; text: "Search words everywhere"; onClicked: Show.library.searchEverywhere() }
            }
            EmptyState {
                anchors.fill: parent; visible: Show.library.kind === ""
                symbol: "folder"; title: "No library"; hint: "Create a library first."
                DSButton { kind: "outline"; text: "New library"; onClicked: Show.library.libraries.newLibrary() }
            }
            DropZone {
                anchors.fill: parent
                takes: root.isPlaylist ? ["things", "entries"] : root.isLibrary ? ["things"] : []
                scrolls: list
                function gap(y) { const r = list.rowAt(0, y); if (r < 0) return y + list.contentY < 0 ? 0 : list.count; const i = list.itemAtIndex(r); return i && y + list.contentY > i.y + i.height / 2 ? r + 1 : r }
                onHeld: (x, y, kind) => { const r = list.rowAt(x, y); root.into = Show.library.drop.fills(r, kind) ? r : -1; root.target = root.isPlaylist && root.into < 0 ? gap(y) : -1 }
                onLeaving: { root.target = -1; root.into = -1 }
                onDropped: (x, y, kind) => { const on = list.rowAt(x, y), fills = Show.library.drop.fills(on, kind), r = fills ? on : gap(y); Show.library.drop.dropOnRow(r < list.count ? r : -1, fills) }
            }
        }
        Hairline { visible: filter.visible }
        // At the foot of a library: narrows its list by name.
        Item {
            id: filter
            visible: root.isLibrary && !Show.library.isEmpty
            Layout.fillWidth: true; implicitHeight: 40
            SearchBox {
                id: words
                anchors { fill: parent; rightMargin: DS.space.s }
                leftPadding: DS.space.l + 15 + DS.space.m
                background: Item { Symbol { x: DS.space.l; anchors.verticalCenter: parent.verticalCenter; name: "line.3.horizontal.decrease"; size: 15; color: words.text ? DS.ink : DS.ink3 } }
                placeholderText: "Filter by name"
                Accessible.description: "Shows only the presentations of this library with these words in their name. Enter opens the first one."
                text: Show.library.filter
                onTextEdited: Show.library.filter = text
                onAccepted: if (Show.library.openFirst()) Show.wantsKeys()
                Keys.onEscapePressed: Show.wantsKeys()
                Keys.onDownPressed: list.forceActiveFocus(Qt.TabFocusReason)
            }
        }
    }
    Connections {
        target: Show.library
        function onFocusFilter() { words.forceActiveFocus(); words.selectAll() }
        function onReveal(row, center) { if (row < 0) return; list.forceLayout(); list.positionViewAtIndex(row, center ? ListView.Center : ListView.Contain) }
    }
    MenuTree { id: menu }
}
