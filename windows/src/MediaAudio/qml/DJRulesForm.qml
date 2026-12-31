import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// One set of rules for every track of the playlist.
ScrollColumn {
    id: root
    readonly property var dj: Media.dj
    readonly property var r: dj.rules
    readonly property bool runsOn: r.ending === "next"
    readonly property bool comesBack: r.ending === "back"
    spacing: DS.space.s
    MediaMenu { id: menu }
    SectionLabel { text: "When a track ends" }
    ColumnLayout {
        Layout.fillWidth: true; Layout.leftMargin: -DS.space.m; Layout.rightMargin: -DS.space.m
        spacing: 2
        Repeater { model: root.dj.endings; ChoiceRow { required property var modelData; Layout.fillWidth: true; text: modelData.title; symbol: modelData.symbol; chosen: modelData.value === root.r.ending; onClicked: root.r.ending = modelData.value } }
    }
    SectionLabel { text: "Tracks"; Layout.topMargin: DS.space.m }
    Toggle { Layout.fillWidth: true; text: "In random order"; checked: root.r.shuffles; onToggled: root.r.shuffles = checked }
    Toggle { visible: root.runsOn; Layout.fillWidth: true; text: "Start over after the last one"; checked: root.r.repeats; onToggled: root.r.repeats = checked }
    Toggle { visible: root.runsOn; Layout.fillWidth: true; text: "Go on where it was left"; checked: root.r.resumes; onToggled: root.r.resumes = checked; Tip { text: "Started again, it continues the track it was left in"; shown: parent.hovered } }
    Toggle { Layout.fillWidth: true; text: "Only the start of each track"; checked: root.r.isShort; onToggled: root.r.isShort = checked }
    Field { visible: root.r.isShort; title: "Length"; Seconds { label: "Seconds to play of each track"; from: 1; to: 3600; value: root.r.longest; onChanged: v => root.r.longest = v } }
    SectionLabel { text: "Sound"; Layout.topMargin: DS.space.m }
    RowLayout {
        Layout.fillWidth: true; Layout.minimumHeight: DS.height.control
        spacing: DS.space.l
        Text { text: "Volume"; font: DS.body; color: DS.ink2 }
        SlimSlider { id: volume; Layout.fillWidth: true; label: "Volume of the playlist"; resetValue: 1; onMoved: root.r.volume = value; Binding on value { value: root.r.volume; when: !volume.pressed } }
        NumberBox { small: true; label: "Volume of the playlist in percent"; from: 0; to: 100; unit: "%"; value: root.r.volume * 100; onChanged: v => root.r.volume = v / 100 }
    }
    Field {
        title: root.runsOn ? "Fade in and out" : root.comesBack ? "Crossfade there and back" : "Fade of the music before"
        Seconds { label: root.comesBack ? "The music before fades out when a track starts, and comes back while the track fades away" : "Fade in seconds"; to: 30; value: root.r.fade; onChanged: v => root.r.fade = v }
    }
    Field { visible: root.runsOn; title: "Crossfade between tracks"; Seconds { label: "Crossfade in seconds"; to: 30; value: root.r.crossfade; onChanged: v => root.r.crossfade = v } }
    SectionLabel { text: "Shortcut"; Layout.topMargin: DS.space.m }
    Field { title: "Key"; ShortcutBox { value: root.r.shortcut; user: s => root.dj.user(s, root.dj.open); onRecorded: s => root.r.shortcut = s } }
    Field { title: "Pressed again"; Choice { look: "pill"; label: "Pressed again"; items: [{ value: "end", title: root.comesBack ? "Music before" : "Fade out" }, { value: "another", title: "Another track" }]; value: root.r.again; onPicked: v => root.r.again = v } }
    DSButton { Layout.topMargin: DS.space.l; Layout.leftMargin: -14; text: "Delete playlist…"; kind: "danger"; onClicked: menu.choose(Media.rows("djDelete", root.dj.open)[0].id) }
}
