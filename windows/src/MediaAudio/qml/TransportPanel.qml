import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// What plays now, and recording.
Item {
    id: root
    implicitHeight: column.implicitHeight
    readonly property bool quiet: !Media.web.isShown && !Media.video.isShown && Media.announcements.kind !== "video" && !Media.audio.isShown
    ColumnLayout {
        id: column
        width: parent.width
        spacing: 0
        LaneSlot { lane: Media.web }
        LaneSlot { lane: Media.video }
        // Still pictures of announcements have nothing to steer; their slides show which one is up.
        LaneSlot { lane: Media.announcements; active: lane.kind === "video" }
        LaneSlot { lane: Media.audio }
        Hairline { visible: !root.quiet }
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.m
            spacing: DS.space.m
            Symbol { visible: root.quiet; name: "play.circle"; size: 16; color: DS.ink3 }
            Text { visible: root.quiet && Media.recorder.phase === "idle"; text: "Nothing is playing"; font: DS.small; color: DS.ink3 }
            Item { Layout.fillWidth: true }
            RecordControl {}
        }
    }
    // The rows stay the same while things play, so that a click is never lost.
    component LaneSlot: Loader {
        id: slot
        required property var lane
        active: lane.isShown
        visible: active
        Layout.fillWidth: true
        sourceComponent: Column {
            Hairline { visible: slot.y > 0; width: parent.width }
            LaneView { lane: slot.lane; width: parent.width }
        }
    }
}
