import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// For the small window beside the clock: what plays, how loud, and a playlist to start.
ColumnLayout {
    id: root
    spacing: 0
    LaneList { id: lanes; inspects: false; Layout.fillWidth: true }
    RowLayout {
        visible: lanes.isQuiet
        Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l
        spacing: DS.space.m
        Symbol { name: "play.circle"; size: 16; color: DS.ink3 }
        Text { Layout.fillWidth: true; text: "Nothing is playing"; font: DS.small; color: DS.ink3 }
    }
    Hairline {}
    RowLayout {
        Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.m
        spacing: DS.space.s
        MasterVolume {}
        IconButton { id: start; visible: Media.hasPlaylists; size: 28; symbol: "music.note.list"; label: "Start a playlist"; onClicked: menu.show("start", "", start) }
    }
    MediaMenu { id: menu }
}
