import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// What plays now, and recording.
ColumnLayout {
    id: root
    spacing: 0
    LaneList { id: lanes; Layout.fillWidth: true }
    Hairline { visible: !lanes.isQuiet }
    RowLayout {
        Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.m
        spacing: DS.space.m
        Symbol { visible: lanes.isQuiet; name: "play.circle"; size: 16; color: DS.ink3 }
        Text { visible: lanes.isQuiet && Media.recorder.phase === "idle"; text: "Nothing is playing"; font: DS.small; color: DS.ink3 }
        Item { Layout.fillWidth: true }
        RecordControl {}
    }
}
