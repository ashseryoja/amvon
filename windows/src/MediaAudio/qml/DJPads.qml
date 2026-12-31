import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// All playlists as large buttons. A click does the same as the shortcut.
ColumnLayout {
    id: root
    readonly property var dj: Media.dj
    readonly property bool hasLists: dj.pads.count > 0
    spacing: 0
    MediaMenu { id: menu }
    Connections { target: root.dj; function onNewPlaylist() { adding.open() } }
    PanelHeader {
        title: "DJ"
        IconButton { id: next; visible: root.hasLists; enabled: Media.audio.isShown; symbol: "forward.end"; label: "Next track"; onClicked: root.dj.perform("next"); Connections { target: root.dj; function onChanged() { next.key = root.dj.keyOf("next") } } Component.onCompleted: key = root.dj.keyOf("next") }
        IconButton { id: stop; visible: root.hasLists; enabled: Media.audio.isShown; symbol: "stop"; label: "Fade out"; onClicked: root.dj.perform("stop"); Connections { target: root.dj; function onChanged() { stop.key = root.dj.keyOf("stop") } } Component.onCompleted: key = root.dj.keyOf("stop") }
        IconButton { id: keys; visible: root.hasLists; symbol: "keyboard"; label: "All shortcuts"; onClicked: shortcuts.open(); DJShortcuts { id: shortcuts; anchor: keys } }
        IconButton { id: plus; symbol: "plus"; label: "Add a playlist"; onClicked: menu.of("djAdd", "", plus); NewDJPlaylist { id: adding; anchor: plus } }
    }
    EmptyState {
        visible: !root.hasLists
        Layout.fillWidth: true; Layout.fillHeight: true
        symbol: "headphones"; title: "No playlists yet"; hint: "One key starts a playlist. An entrance ends, and the music before goes on."
        DSButton { text: "New playlist"; kind: "primary"; onClicked: adding.open() }
        DSButton { text: "From QLab…"; kind: "outline"; onClicked: root.dj.pickQLab() }
    }
    ListView {
        id: view
        visible: root.hasLists
        Layout.fillWidth: true; Layout.fillHeight: true
        readonly property bool takesKeys: activeFocus && !Media.passes
        model: root.dj.pads
        spacing: DS.space.m
        leftMargin: DS.space.m; rightMargin: DS.space.m; topMargin: DS.space.m; bottomMargin: DS.space.m
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        acceptedButtons: Qt.NoButton
        activeFocusOnTab: true
        highlightFollowsCurrentItem: false
        ScrollBar.vertical: SlimScrollBar {}
        WheelScroll { flickable: view }
        Keys.onPressed: e => {
            const id = root.dj.pads.keyAt(currentIndex)
            if (e.key === Qt.Key_Down || e.key === Qt.Key_Up) { currentIndex = Math.max(0, Math.min(count - 1, currentIndex + (e.key === Qt.Key_Down ? 1 : -1))); positionViewAtIndex(currentIndex, ListView.Contain) }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) root.dj.press(id)
            else if (e.key === Qt.Key_Right) root.dj.show(id)
            else if (e.key === Qt.Key_Menu || (e.key === Qt.Key_F10 && e.modifiers & Qt.ShiftModifier)) menu.of("djPad", id)
            else { BinKeys.pass(e, view); return }
            e.accepted = true
        }
        delegate: DJPad { width: view.width - 2 * DS.space.m; isCurrent: view.activeFocus && view.currentIndex === index; onMenuWanted: menu.of("djPad", key) }
    }
}
