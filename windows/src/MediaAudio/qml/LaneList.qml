import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// Everything that plays, one row for each layer.
ColumnLayout {
    id: root
    /// The button that opens the inspector.
    property bool inspects: true
    readonly property bool isQuiet: !Media.web.isShown && !Media.video.isShown && Media.announcements.kind !== "video" && !Media.audio.isShown
    spacing: 0
    LaneSlot { lane: Media.web }
    LaneSlot { lane: Media.video }
    // Still pictures of announcements have nothing to steer; their slides show which one is up.
    LaneSlot { lane: Media.announcements; active: lane.kind === "video" }
    LaneSlot { lane: Media.audio }
    // The rows stay the same while things play, so that a click is never lost.
    component LaneSlot: Loader {
        id: slot
        required property var lane
        active: lane.isShown
        visible: active
        Layout.fillWidth: true
        sourceComponent: Column {
            Hairline { visible: slot.y > 0; width: parent.width }
            LaneView { lane: slot.lane; inspects: root.inspects; width: parent.width }
        }
    }
}
