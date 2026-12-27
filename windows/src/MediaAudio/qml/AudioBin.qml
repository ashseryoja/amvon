import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// The music: one playlist at a time, in its order.
Item {
    id: root
    readonly property var bin: Media.tracks
    readonly property var lane: Media.audio
    readonly property var queue: Media.upNext
    property bool searching: false
    MediaMenu { id: menu }
    Component.onCompleted: bin.look()
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.m
            spacing: 2
            TitleMenu { text: root.bin.title; font: DS.display(13); tip: "Audio playlist"; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); onClicked: menu.show("trackLists", "", this) }
            Item { Layout.fillWidth: true; Layout.minimumWidth: DS.space.m }
            IconButton { symbol: "magnifyingglass"; label: "Search tracks"; active: root.searching; onClicked: { root.searching = !root.searching; root.bin.search = ""; if (root.searching) field.forceActiveFocus() } }
            IconButton { symbol: "shuffle"; label: "Shuffle"; active: root.bin.shuffles; enabled: root.bin.hasPlaylist; onClicked: root.bin.shuffles = !root.bin.shuffles }
            IconButton { symbol: "repeat"; label: "Repeat the playlist"; active: root.bin.repeats; enabled: root.bin.hasPlaylist; onClicked: root.bin.repeats = !root.bin.repeats }
            IconButton { symbol: "plus"; label: "Add tracks"; onClicked: root.bin.addFiles() }
        }
        TextBox { id: field; visible: root.searching; Layout.fillWidth: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l; Layout.bottomMargin: DS.space.m; placeholderText: "Search"; Accessible.name: "Search tracks"; symbol: "magnifyingglass"; onTextEdited: root.bin.search = text; onVisibleChanged: if (!visible) clear(); Keys.onEscapePressed: { root.searching = false; root.bin.search = "" } }
        TrackList {
            Layout.fillWidth: true; Layout.fillHeight: true
            bin: root.bin
            stateOf: key => root.lane.key === key ? root.lane.isPlaying ? "playing" : "paused" : ""
            queueOf: key => root.queue.indexOf(key)
            onMenuWanted: key => menu.show("track", key)
        }
        Hairline {}
        ColumnLayout {
            Layout.fillWidth: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l; Layout.topMargin: DS.space.m; Layout.bottomMargin: DS.space.m
            spacing: DS.space.s
            MasterVolume {}
            RowLayout {
                spacing: DS.space.s
                PillChoice { id: device; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); label: "Audio output"; items: Media.outputs; value: Media.settings.outputDevice; onPicked: v => Media.settings.outputDevice = v }
                Item { Layout.fillWidth: true }
                Text { text: "Crossfade"; font: DS.caption; color: DS.ink3 }
                SmallNumber { implicitWidth: 48; label: "Crossfade in seconds"; from: 0; to: 30; step: 0.1; decimals: 1; unit: "s"; value: Media.settings.crossfade; onChanged: v => Media.settings.crossfade = v }
            }
        }
    }
}
