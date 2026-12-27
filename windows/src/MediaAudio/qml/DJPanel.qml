import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// Playlists that start with one key and give way to each other.
Item {
    id: root
    readonly property var dj: Media.dj
    Component.onCompleted: dj.tracks.look()
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Loader { Layout.fillWidth: true; Layout.fillHeight: true; sourceComponent: root.dj.open === "" ? pads : page }
        Hairline { visible: Media.notice.text !== undefined }
        NoticeBar {}
        Hairline {}
        MasterVolume { Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l; Layout.topMargin: DS.space.m; Layout.bottomMargin: DS.space.m }
    }
    Component { id: pads; DJPads {} }
    Component { id: page; DJPage {} }
}
