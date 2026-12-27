import QtQuick

/// Even scrolling with a mouse wheel or a touchpad, without the swing Qt adds. Put one into any Flickable, ListView or GridView: `WheelScroll { flickable: list }`.
WheelHandler {
    id: root
    required property Flickable flickable
    property real goal: 0
    property bool horizontal: false
    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    readonly property NumberAnimation glide: NumberAnimation { target: root.flickable; property: root.horizontal ? "contentX" : "contentY"; duration: 160; easing.type: Easing.OutCubic }
    onWheel: e => {
        const f = flickable, size = horizontal ? f.contentWidth - f.width : f.contentHeight - f.height, low = horizontal ? f.originX : f.originY
        if (size <= 0) { e.accepted = false; return }
        const now = horizontal ? f.contentX : f.contentY, clamp = v => Math.max(low, Math.min(low + size, v))
        if (e.pixelDelta.y !== 0 || e.pixelDelta.x !== 0) { glide.stop(); const d = horizontal && e.pixelDelta.x !== 0 ? e.pixelDelta.x : e.pixelDelta.y; if (horizontal) f.contentX = clamp(now - d); else f.contentY = clamp(now - d); return }
        // A notch is 120: about three rows.
        goal = clamp((glide.running ? goal : now) - e.angleDelta.y / 120 * 96)
        glide.stop(); glide.to = goal; glide.start()
    }
}
