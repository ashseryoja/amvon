import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// One playlist: its tracks, or the rules for all of them.
ColumnLayout {
    id: root
    readonly property var dj: Media.dj
    spacing: 0
    MediaMenu { id: menu }
    NameAsk { id: names }
    RowLayout {
        Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.l
        spacing: 2
        IconButton { symbol: "chevron.left"; label: "All playlists"; onClicked: root.dj.show("") }
        TitleMenu { text: root.dj.openName; font: DS.display(13); tip: "Rename"; symbolless: true; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); onClicked: names.ask("Playlist name", root.dj.openName, "Save", n => root.dj.rename(n)) }
        Item { Layout.fillWidth: true; Layout.minimumWidth: DS.space.m }
        IconButton { symbol: "slider.horizontal.3"; label: "Rules for the whole playlist"; active: root.dj.showsRules; onClicked: root.dj.showsRules = !root.dj.showsRules }
        IconButton { id: plus; symbol: "plus"; label: "Add tracks"; onClicked: { if (Media.rows("djTracks").length > 1) menu.show("djTracks", "", plus); else root.dj.tracks.addFiles() } }
    }
    Loader { Layout.fillWidth: true; Layout.fillHeight: true; sourceComponent: root.dj.showsRules ? rules : tracks }
    Component {
        id: tracks
        TrackList {
            readonly property var lane: Media.audio
            readonly property string waiting: root.dj.waiting
            bin: root.dj.tracks
            stateOf: key => lane.key === key ? lane.isPlaying ? "playing" : "paused" : waiting === key ? "paused" : ""
            onMenuWanted: key => menu.show("djTrack", key)
        }
    }
    Component { id: rules; DJRulesForm {} }
}
