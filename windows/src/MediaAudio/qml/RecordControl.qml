import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// Starts and stops the recording, and says how it goes.
RowLayout {
    id: root
    readonly property var recorder: Media.recorder
    readonly property bool on: recorder.isRecording
    readonly property bool finishing: recorder.phase === "finishing"
    spacing: DS.space.m
    Text { visible: root.on; text: Media.passed(root.recorder.elapsed); font: DS.digits(15); color: DS.ink; Accessible.name: "Recorded " + text }
    Text { visible: root.finishing; text: "Saving…"; font: DS.small; color: DS.ink }
    Text { visible: root.on && root.recorder.dropped > 0; text: root.recorder.dropped + " dropped"; font: DS.caption; color: DS.warn; HoverHandler { id: onDropped } Tip { text: "Frames that were not written because this computer was too busy"; shown: onDropped.hovered } }
    Text { visible: root.on && root.recorder.lowSpace; text: Qt.locale().formattedDataSize(Math.max(0, root.recorder.freeBytes), 1, Locale.DataSizeSIFormat) + " left"; font: DS.caption; color: DS.warn; HoverHandler { id: onSpace } Tip { text: "The disk is filling up"; shown: onSpace.hovered } }
    // Recording counts as on air, so it is red as long as it runs.
    DSButton { text: root.on ? "Stop" : "Record"; symbol: root.on ? "stop.fill" : "record.circle"; kind: root.on ? "live" : "outline"; enabled: !root.finishing; tip: root.on ? "Stop recording “" + root.recorder.screenName + "”" : "Record the audience screen"; onClicked: Media.record(!root.on) }
}
