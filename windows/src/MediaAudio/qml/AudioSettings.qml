import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

ColumnLayout {
    id: root
    readonly property var set: Media.settings
    spacing: DS.space.s
    SectionLabel { text: "Output" }
    Field { title: "Play sound through"; Choice { look: "pill"; label: "Audio output"; items: Media.outputs; value: root.set.outputDevice; onPicked: v => root.set.outputDevice = v } }
    Field { visible: root.set.outputDevice === ""; title: "System output now"; Text { text: Media.defaultOutput || "None"; font: DS.body; color: DS.ink3 } }
    ValueSlider { title: "Volume"; neutral: 1; unit: "%"; factor: 100; value: root.set.masterVolume; onChanged: v => root.set.masterVolume = v }
    SectionLabel { text: "Fades between tracks"; Layout.topMargin: DS.space.xl }
    Field { title: "Crossfade"; Seconds { label: "Crossfade"; to: 30; value: root.set.crossfade; onChanged: v => root.set.crossfade = v } }
    Field { title: "Fade in from silence"; Seconds { label: "Fade in from silence"; to: 30; value: root.set.fadeIn; onChanged: v => root.set.fadeIn = v } }
    Field { title: "Fade out when cleared"; Seconds { label: "Fade out when cleared"; to: 30; value: root.set.fadeOut; onChanged: v => root.set.fadeOut = v } }
    SectionLabel { text: "Tracks and transport"; Layout.topMargin: DS.space.xl }
    Field { title: "New tracks at the end"; Choice { look: "pill"; label: "New tracks at the end"; items: Media.soundModes; value: root.set.audioPlayback; onPicked: v => root.set.audioPlayback = v } }
    Field { title: "Jump buttons move by"; Seconds { label: "Jump buttons move by"; from: 1; to: 600; step: 1; value: root.set.jump; onChanged: v => root.set.jump = v } }
}
