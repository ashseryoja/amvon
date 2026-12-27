import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.MediaAudio

/// Pictures, videos and inputs: playlists on the left, what is in them on the right.
Item {
    id: root
    readonly property var bin: Media.bin
    readonly property var set: Media.settings
    readonly property bool isList: set.showsList
    readonly property bool hidden: set.hidesLists
    clip: true
    implicitHeight: 216
    MediaMenu { id: menu }
    Component.onCompleted: bin.look()

    Item {
        id: column
        width: 176; height: parent.height
        x: root.hidden ? -width - 1 : 0
        opacity: root.hidden ? 0 : 1
        visible: opacity > 0
        Behavior on x { NumberAnimation { duration: DS.base; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: DS.base; easing.type: Easing.OutCubic } }
        PanelHeader { id: head; width: parent.width; title: "Media"; IconButton { symbol: "plus"; label: "New playlist"; onClicked: menu.choose(Media.rows("newPlace")[0].id) } }
        PlaceList { anchors { top: head.bottom; bottom: parent.bottom; left: parent.left; right: parent.right } onMenuWanted: key => menu.show("place", key) }
        Hairline { vertical: true; anchors { right: parent.right; top: parent.top; bottom: parent.bottom } }
    }
    ColumnLayout {
        anchors { fill: parent; leftMargin: column.x + column.width > 0 ? column.x + column.width : 0 }
        spacing: 0
        RowLayout {
            id: header
            Layout.fillWidth: true; Layout.preferredHeight: 44
            Layout.leftMargin: DS.space.s; Layout.rightMargin: DS.space.m
            spacing: DS.space.m
            IconButton { symbol: "sidebar.left"; label: root.hidden ? "Show the list of playlists" : "Hide the list of playlists"; size: 28; onClicked: root.set.hidesLists = !root.hidden }
            TitleMenu { text: root.bin.title; isMenu: root.hidden; tip: "Choose a playlist"; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); Layout.minimumWidth: 40; Layout.leftMargin: -DS.space.xs; onClicked: menu.show("places", "", this) }
            Text { text: root.bin.items.count; font: DS.small; color: DS.ink3 }
            LostButton { visible: root.bin.missing > 0 && !root.bin.showsInputs; text: root.bin.missing + " missing"; onClicked: Media.locateAll() }
            Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }
            SearchCapsule { id: find; visible: header.width >= 250; Layout.fillWidth: true; Layout.minimumWidth: 70; Layout.preferredWidth: 150; Layout.maximumWidth: 170; Accessible.name: "Search media"; onTextEdited: root.bin.search = text; Connections { target: root.bin; function onChanged() { if (root.bin.search === "" && find.text !== "" && !find.activeFocus) find.clear() } } }
            PillChoice { visible: header.width >= 400; label: "Transition between media"; items: Media.transitions; value: root.set.transitionKind; onPicked: v => root.set.transitionKind = v; most: 110 }
            SmallNumber { visible: header.width >= 460 && root.set.transitionKind !== "cut"; implicitWidth: 48; label: "Transition length in seconds"; from: 0; to: 30; step: 0.1; decimals: 1; unit: "s"; value: root.set.transitionLength; onChanged: v => root.set.transitionLength = v }
            SlimSlider { id: size; visible: header.width >= 540 && !root.isList; Layout.preferredWidth: 64; label: "Thumbnail size"; from: 84; to: 260; onMoved: root.set.thumbnailWidth = value; Binding on value { value: root.set.thumbnailWidth; when: !size.pressed } Tip { text: "Thumbnail size"; shown: size.hovered && !size.pressed } }
            IconButton { symbol: root.isList ? "square.grid.2x2" : "list.bullet"; label: root.isList ? "Show as grid" : "Show as list"; onClicked: root.set.showsList = !root.isList; Layout.rightMargin: -DS.space.s }
            IconButton { id: add; symbol: "plus"; label: root.bin.showsInputs ? "Add input" : "Add files"; onClicked: if (root.bin.showsInputs) menu.show("inputs", "", add); else root.bin.addFiles() }
        }
        NoticeBar {}
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            Loader { id: place; anchors.fill: parent; focus: true; active: root.bin.items.count > 0; sourceComponent: root.isList ? rows : grid }
            Loader {
                anchors.fill: parent
                active: root.bin.items.count === 0
                sourceComponent: root.bin.search !== "" ? nothing : root.bin.showsInputs ? noInputs : noMedia
            }
            ItemDrops { id: drops; anchors.fill: parent; bin: root.bin; view: place.item; across: !root.isList }
        }
    }
    Component { id: nothing; EmptyState { symbol: "magnifyingglass"; title: "Nothing found"; hint: "No name contains “" + root.bin.search + "”." } }
    Component { id: noInputs; EmptyState { symbol: "video"; title: "No video inputs"; hint: "Add a camera, a capture device or the test pattern."; DSButton { text: "Add input"; kind: "outline"; onClicked: menu.show("inputs", "", this) } } }
    Component { id: noMedia; EmptyState { symbol: "photo.on.rectangle.angled"; title: "No media yet"; hint: "Drop pictures, videos or whole folders here."; DSButton { text: "Add files"; kind: "outline"; onClicked: root.bin.addFiles() } } }

    Component {
        id: grid
        GridView {
            id: view
            readonly property bool takesKeys: activeFocus
            readonly property real gap: DS.space.m
            readonly property real room: width - 2 * DS.space.l
            readonly property int columns: Math.max(1, Math.floor((room + gap) / (root.set.thumbnailWidth + gap)))
            readonly property real cell: Math.floor(Math.min((room - gap * (columns - 1)) / columns, root.set.thumbnailWidth * 1.4))
            model: root.bin.items
            leftMargin: DS.space.l; bottomMargin: DS.space.l
            cellWidth: cell + gap; cellHeight: Math.round(cell * 9 / 16) + 5 + 15 + gap
            rightMargin: width - leftMargin - columns * cellWidth
            clip: true; reuseItems: true; cacheBuffer: 200
            boundsBehavior: Flickable.StopAtBounds
            acceptedButtons: Qt.NoButton
            activeFocusOnTab: true
            highlightFollowsCurrentItem: false
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: view }
            Keys.onPressed: e => root.typed(e, view, columns)
            TapHandler { onTapped: view.forceActiveFocus() }
            delegate: MediaCard {
                width: view.cell; height: view.cellHeight - view.gap
                selected: root.bin.selection.includes(key); live: root.bin.onAir.includes(key); aimed: drops.target === key
                onPicked: m => { view.forceActiveFocus(Qt.MouseFocusReason); root.bin.click(key, m) }
                onMenuWanted: menu.show("item", key)
                onDragged: from => root.bin.drag(key, from)
                onEditWanted: Media.inspect(key)
                Component.onCompleted: root.bin.want(key)
                GridView.onReused: root.bin.want(key)
            }
        }
    }
    Component {
        id: rows
        ListView {
            id: view
            readonly property bool takesKeys: activeFocus
            model: root.bin.items
            spacing: 1
            leftMargin: DS.space.m; rightMargin: DS.space.m; bottomMargin: DS.space.m
            clip: true; reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            acceptedButtons: Qt.NoButton
            activeFocusOnTab: true
            highlightFollowsCurrentItem: false
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: view }
            Keys.onPressed: e => root.typed(e, view, 1)
            delegate: MediaRow {
                width: view.width - 2 * DS.space.m
                selected: root.bin.selection.includes(key); live: root.bin.onAir.includes(key); aimed: drops.target === key
                onPicked: m => { view.forceActiveFocus(Qt.MouseFocusReason); root.bin.click(key, m) }
                onMenuWanted: menu.show("item", key)
                onDragged: from => root.bin.drag(key, from)
                Component.onCompleted: root.bin.want(key)
                ListView.onReused: root.bin.want(key)
            }
        }
    }
    function typed(e, view, columns) { BinKeys.typed(e, root.bin, view, columns, key => menu.show("item", key)) }
    // Something was asked to be shown here, for example by a search.
    Connections { target: Media; function onFound(id) { if (place.item) { const i = root.bin.items; for (let n = 0; n < i.count; ++n) if (i.keyAt(n) === id) { place.item.positionViewAtIndex(n, 0); place.item.forceActiveFocus(); break } } } }
}
