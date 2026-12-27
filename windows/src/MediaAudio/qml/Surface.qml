import QtQuick
import QtMultimedia
import Amvon.MediaAudio

/// One picture on one output, preview or signal: its size on the screen, mirroring and effects.
SurfaceItem {
    id: root
    anchors.fill: parent
    clip: true
    readonly property size natural: feed.size.width > 0 && feed.size.height > 0 ? feed.size : Qt.size(width, height)
    readonly property real k: feed.scaling === "fill" ? Math.max(width / natural.width, height / natural.height) : Math.min(width / natural.width, height / natural.height)
    readonly property bool blurs: feed.blur > 0
    property real blend: 1
    function follow() {
        dissolve.stop();
        blend = feed.blendNow();
        if (blend < 1) { dissolve.duration = (1 - blend) * feed.dissolve * 1000; dissolve.start(); }
    }
    NumberAnimation { id: dissolve; target: root; property: "blend"; to: 1 }
    Connections { target: root.feed; function onBlendChanged() { root.follow(); } }
    Component.onCompleted: follow()

    Rectangle { visible: root.feed.isOpaque; anchors.fill: parent; color: "#000000" }

    // Beside a picture that is not as wide as the screen: the same picture, large, blurred and darker.
    Loader {
        anchors.fill: parent
        active: root.feed.scaling === "fitWithBlur" && root.feed.hasPicture
        sourceComponent: Item {
            id: back
            readonly property real cover: Math.max(root.width / place.width, root.height / place.height)
            transform: Scale { origin.x: root.width / 2; origin.y: root.height / 2; xScale: root.feed.flipHorizontal ? -1 : 1; yScale: root.feed.flipVertical ? -1 : 1 }
            BlurredCopy {
                anchors.centerIn: parent
                width: place.width * back.cover; height: place.height * back.cover
                source: root.feed.hasEffects ? effects : raw
                // Seen only blurred, so a small copy is enough.
                sigma: Math.max(width, height) * 9 / 240
                brightness: -0.12
            }
        }
    }
    Item {
        id: place
        anchors.centerIn: parent
        width: root.feed.scaling === "stretch" ? root.width : root.natural.width * root.k
        height: root.feed.scaling === "stretch" ? root.height : root.natural.height * root.k
        transform: Scale { origin.x: place.width / 2; origin.y: place.height / 2; xScale: root.feed.flipHorizontal ? -1 : 1; yScale: root.feed.flipVertical ? -1 : 1 }
        Item {
            id: raw
            anchors.fill: parent
            Loader { anchors.fill: parent; active: root.feed.isStill; sourceComponent: StillView { image: root.feed.still } }
            Loader { anchors.fill: parent; active: !root.feed.isStill; z: root.feed.top === 0 ? 1 : 0; opacity: root.feed.top === 0 ? root.blend : 1; sourceComponent: VideoOutput { fillMode: VideoOutput.Stretch; Component.onCompleted: root.attach(0, videoSink) } }
            Loader { anchors.fill: parent; active: !root.feed.isStill && root.feed.isDouble; z: root.feed.top === 1 ? 1 : 0; opacity: root.feed.top === 1 ? root.blend : 1; sourceComponent: VideoOutput { fillMode: VideoOutput.Stretch; Component.onCompleted: root.attach(1, videoSink) } }
        }
        Loader {
            id: effects
            anchors.fill: parent
            active: root.feed.hasEffects
            sourceComponent: BlurredCopy {
                source: raw; hidesSource: true
                sigma: root.feed.blur * Math.min(width, height) * 0.05
                brightness: root.feed.brightness * 0.5; contrast: root.feed.contrast; saturation: root.feed.saturation; hue: root.feed.hue
                monochrome: root.feed.monochrome; sepia: root.feed.sepia; tint: root.feed.tint; tintAmount: root.feed.tintAmount; vignette: root.feed.vignette
            }
        }
    }
}
