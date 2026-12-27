import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.MediaAudio

/// Everything, the video inputs, the playlists and their folders.
ListView {
    id: root
    readonly property var bin: Media.bin
    signal menuWanted(string key)
    readonly property bool takesKeys: activeFocus
    model: bin.places
    spacing: 1
    leftMargin: DS.space.m; rightMargin: DS.space.m; bottomMargin: DS.space.m
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    acceptedButtons: Qt.NoButton
    activeFocusOnTab: true
    highlightFollowsCurrentItem: false
    ScrollBar.vertical: SlimScrollBar {}
    WheelScroll { flickable: root }
    Keys.onPressed: e => {
        if (e.key === Qt.Key_Down || e.key === Qt.Key_Up) currentIndex = Math.max(0, Math.min(count - 1, currentIndex + (e.key === Qt.Key_Down ? 1 : -1)))
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) { if (currentItem) currentItem.use() }
        else if (e.key === Qt.Key_Menu || (e.key === Qt.Key_F10 && e.modifiers & Qt.ShiftModifier)) { if (currentItem && currentItem.kind === "list") menuWanted(currentItem.key) }
        else return
        positionViewAtIndex(currentIndex, ListView.Contain)
        e.accepted = true
    }
    delegate: BinCell {
        id: cell
        required property int index
        required property string key
        required property string kind
        required property string name
        required property string symbol
        required property string detail
        required property bool isOpen
        readonly property bool selected: kind !== "folder" && root.bin.playlist === key
        function use() { root.currentIndex = index; if (kind === "folder") root.bin.toggleFolder(name); else root.bin.playlist = key }
        width: root.width - 2 * DS.space.m; height: kind === "folder" ? 28 : DS.height.row
        Accessible.name: kind === "folder" ? "Folder " + name : name
        Accessible.selected: selected
        onPicked: use()
        onMenuWanted: if (kind === "list") root.menuWanted(key)
        onDragged: from => { if (kind === "list") root.bin.dragPlaylist(key, from) }
        Rectangle { anchors.fill: parent; radius: DS.radius.s; color: cell.selected || drops.containsDrag ? DS.selected : cell.containsMouse && cell.kind !== "folder" ? DS.hover : "transparent"; border.color: DS.line3; border.width: root.activeFocus && cell.index === root.currentIndex ? 1 : 0 }
        Symbol { visible: cell.kind === "folder"; x: 8; anchors.verticalCenter: parent.verticalCenter; name: "chevron.right"; size: 10; color: DS.ink3; rotation: cell.isOpen ? 90 : 0; Behavior on rotation { NumberAnimation { duration: DS.quick } } }
        Symbol { visible: cell.symbol !== ""; x: 8; anchors.verticalCenter: parent.verticalCenter; name: cell.symbol; size: 15; color: cell.selected ? DS.ink : DS.ink2 }
        Text { x: cell.kind === "folder" ? 24 : cell.symbol ? 34 : 8; anchors.verticalCenter: parent.verticalCenter; width: count.x - x - 6; text: cell.name; font: cell.kind === "folder" ? DS.caption : DS.body; color: cell.kind === "folder" ? DS.ink3 : cell.selected ? DS.ink : DS.ink2; elide: Text.ElideRight }
        Text { id: count; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: cell.detail; font: DS.caption; color: DS.ink4 }
        DropArea {
            id: drops
            property string what
            anchors.fill: parent
            enabled: cell.kind === "list"
            onEntered: d => { what = root.bin.accepts(d.formats); if (what === "") d.accepted = false }
            onDropped: d => { if (root.bin.dropOn(cell.key, what, d.urls)) d.accept(Qt.CopyAction) }
        }
    }
}
