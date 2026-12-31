import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// What the playlist is for decides how it ends; the rest can be set later.
Popover {
    id: root
    property string ending: "next"
    readonly property var all: Media.dj.endings
    readonly property string use: { const e = all.find(x => x.value === ending); return e ? e.use : "" }
    function finish() { close(); Media.dj.addPlaylist(name.text, ending) }
    onAboutToShow: { ending = Media.dj.suggested; name.clear() }
    onOpened: name.forceActiveFocus()
    padding: DS.space.l
    width: 340
    contentItem: ColumnLayout {
        spacing: DS.space.m
        Text { text: "New playlist"; font: DS.title; color: DS.ink }
        TextBox { id: name; Layout.fillWidth: true; placeholderText: root.use; Accessible.name: "Name"; onAccepted: root.finish() }
        ColumnLayout {
            Layout.fillWidth: true; spacing: 2
            Repeater { model: root.all; ChoiceRow { required property var modelData; Layout.fillWidth: true; text: modelData.explanation; symbol: modelData.symbol; chosen: modelData.value === root.ending; onClicked: root.ending = modelData.value } }
        }
        RowLayout {
            Layout.topMargin: DS.space.xs; spacing: DS.space.m
            Item { Layout.fillWidth: true }
            DSButton { text: "Cancel"; onClicked: root.close() }
            DSButton { text: "Create"; kind: "primary"; onClicked: root.finish() }
        }
    }
}
