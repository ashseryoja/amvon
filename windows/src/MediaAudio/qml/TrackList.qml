import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.MediaAudio

/// Tracks to click, sort and drop files on.
Item {
    id: root
    required property var bin
    property var stateOf: () => ""
    property var queueOf: () => -1
    property alias list: view
    signal menuWanted(string key)
    /// From the field to search with to the first track that was found.
    function find() { if (view.count > 0) { root.bin.clearSelection(); root.bin.step(1); view.positionViewAtBeginning(); view.forceActiveFocus() } }
    ListView {
        id: view
        anchors.fill: parent
        readonly property bool takesKeys: activeFocus && !Media.passes
        model: root.bin.items
        spacing: 1
        leftMargin: DS.space.m; rightMargin: DS.space.m; bottomMargin: DS.space.m
        clip: true; reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        acceptedButtons: Qt.NoButton
        activeFocusOnTab: count > 0
        highlightFollowsCurrentItem: false
        ScrollBar.vertical: SlimScrollBar {}
        WheelScroll { flickable: view }
        Keys.onPressed: e => BinKeys.typed(e, root.bin, view, 1, key => root.menuWanted(key))
        TapHandler { onTapped: { root.bin.clearSelection(); view.forceActiveFocus() } }
        delegate: TrackRow {
            width: view.width - 2 * DS.space.m
            selected: root.bin.selection.includes(key); aimed: drops.target === key
            state_: root.stateOf(key); queue: root.queueOf(key)
            onPicked: m => { view.forceActiveFocus(Qt.MouseFocusReason); root.bin.click(key, m) }
            onMenuWanted: root.menuWanted(key)
            onDragged: from => root.bin.drag(key, from)
            Component.onCompleted: root.bin.want(key)
            ListView.onReused: root.bin.want(key)
        }
    }
    Loader {
        anchors.fill: parent
        active: root.bin.items.count === 0
        sourceComponent: root.bin.search !== "" ? nothing : empty
    }
    Component { id: nothing; EmptyState { symbol: "magnifyingglass"; title: "Nothing found"; hint: "No track contains “" + root.bin.search + "”." } }
    Component { id: empty; EmptyState { symbol: "music.note.list"; title: "No tracks yet"; hint: "Drop audio files or folders here."; DSButton { text: "Add tracks"; kind: "outline"; onClicked: root.bin.addFiles() } } }
    ItemDrops { id: drops; anchors.fill: parent; bin: root.bin; view: view }
}
