import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// The volume of everything this program plays.
RowLayout {
    id: root
    readonly property real level: Media.settings.masterVolume
    spacing: DS.space.m
    Layout.fillWidth: true
    Symbol { Layout.preferredWidth: 18; name: root.level === 0 ? "speaker.slash" : "speaker.wave.2"; size: 15; color: DS.ink3 }
    SlimSlider { id: slider; Layout.fillWidth: true; label: "Master volume"; resetValue: 1; onMoved: Media.settings.masterVolume = value; Binding on value { value: root.level; when: !slider.pressed } Tip { text: "Master volume for media and audio"; shown: slider.hovered && !slider.pressed } }
    Text { Layout.preferredWidth: 40; horizontalAlignment: Text.AlignRight; text: Math.round(root.level * 100) + " %"; font: Qt.font({ family: DS.caption.family, pixelSize: DS.caption.pixelSize, features: { "tnum": 1 } }); color: DS.ink3 }
}
