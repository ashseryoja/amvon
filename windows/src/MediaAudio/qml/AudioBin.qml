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
        // The first Esc empties the field with the search, and only the next one comes here: it puts the field away.
        Keys.onEscapePressed: e => { if (field.activeFocus) root.searching = false; else e.accepted = false }
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.m
            spacing: 2
            TitleMenu { text: root.bin.title; font: DS.display(13); tip: "Audio playlist"; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); onClicked: menu.of("trackLists", "", this) }
            Item { Layout.fillWidth: true; Layout.minimumWidth: DS.space.m }
            IconButton { symbol: "magnifyingglass"; label: "Search tracks"; active: root.searching; onClicked: { root.searching = !root.searching; root.bin.search = ""; if (root.searching) field.forceActiveFocus() } }
            IconButton { symbol: "shuffle"; label: "Shuffle"; active: root.bin.shuffles; enabled: root.bin.hasPlaylist; onClicked: root.bin.shuffles = !root.bin.shuffles }
            IconButton { symbol: "repeat"; label: "Repeat the playlist"; active: root.bin.repeats; enabled: root.bin.hasPlaylist; onClicked: root.bin.repeats = !root.bin.repeats }
            IconButton { symbol: "plus"; label: "Add tracks"; onClicked: root.bin.addFiles() }
        }
        SearchBox {
            id: field
            visible: root.searching; Layout.fillWidth: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l; Layout.bottomMargin: DS.space.m
            placeholderText: "Search tracks"
            onTextEdited: root.bin.search = text
            onVisibleChanged: if (!visible) clear()
            Keys.onReturnPressed: tracks.find()
            Keys.onDownPressed: tracks.find()
            // Another playlist was chosen: nothing is looked for any more.
            Connections { target: root.bin; function onChanged() { if (root.bin.search === "" && field.text !== "" && !field.activeFocus) root.searching = false } }
        }
        TrackList {
            id: tracks
            Layout.fillWidth: true; Layout.fillHeight: true
            bin: root.bin
            stateOf: key => root.lane.key === key ? root.lane.isPlaying ? "playing" : "paused" : ""
            queueOf: key => root.queue.indexOf(key)
            onMenuWanted: key => menu.of("track", key)
        }
        Hairline {}
        ColumnLayout {
            Layout.fillWidth: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l; Layout.topMargin: DS.space.m; Layout.bottomMargin: DS.space.m
            spacing: DS.space.s
            MasterVolume {}
            RowLayout {
                spacing: DS.space.s
                Choice { id: device; look: "small"; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); label: "Audio output"; items: Media.outputs; value: Media.settings.outputDevice; onPicked: v => Media.settings.outputDevice = v }
                Item { Layout.fillWidth: true }
                Text { text: "Crossfade"; font: DS.caption; color: DS.ink3 }
                Seconds { label: "Crossfade in seconds"; to: 30; value: Media.settings.crossfade; onChanged: v => Media.settings.crossfade = v }
            }
        }
    }
}
