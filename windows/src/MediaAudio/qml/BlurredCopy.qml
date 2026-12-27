import QtQuick

/// The picture of another item with colours and focus changed, drawn by the graphics chip. Without a blur it costs one pass.
Item {
    id: root
    required property Item source
    property bool hidesSource: false
    /// Of the blur, in the units of this item.
    property real sigma: 0
    property real brightness: 0
    property real contrast: 1
    property real saturation: 1
    property real hue: 0
    property real monochrome: 0
    property real sepia: 0
    property color tint: "#ffffff"
    property real tintAmount: 0
    property real vignette: 0
    readonly property bool blurs: sigma > 0.2
    // Blurred pictures have no detail, so the wider the blur, the smaller the copies it is made with.
    readonly property real shrink: Math.max(1, sigma / 4)
    readonly property size small: Qt.size(Math.max(2, Math.ceil(width / shrink)), Math.max(2, Math.ceil(height / shrink)))

    ShaderEffectSource { id: whole; anchors.fill: parent; sourceItem: root.source; hideSource: root.hidesSource; visible: false; mipmap: root.blurs; smooth: true }
    Loader {
        id: soft
        active: root.blurs
        sourceComponent: Item {
            property alias result: second
            ShaderEffect {
                id: across
                width: root.small.width; height: root.small.height; visible: false
                property var source: whole
                property vector2d way: Qt.vector2d(1 / width, 0)
                property real sigma: root.sigma / root.shrink
                fragmentShader: "qrc:/amvon/mediaaudio/blur.frag.qsb"
            }
            ShaderEffectSource { id: first; sourceItem: across; textureSize: root.small; visible: false; wrapMode: ShaderEffectSource.ClampToEdge }
            ShaderEffect {
                id: down
                width: root.small.width; height: root.small.height; visible: false
                property var source: first
                property vector2d way: Qt.vector2d(0, 1 / height)
                property real sigma: root.sigma / root.shrink
                fragmentShader: "qrc:/amvon/mediaaudio/blur.frag.qsb"
            }
            ShaderEffectSource { id: second; sourceItem: down; textureSize: root.small; visible: false; smooth: true }
        }
    }
    ShaderEffect {
        anchors.fill: parent
        property var source: soft.item ? soft.item.result : whole
        property real brightness: root.brightness
        property real contrast: root.contrast
        property real saturation: root.saturation
        property real hue: root.hue * Math.PI / 180
        property real monochrome: root.monochrome
        property real sepia: root.sepia
        property real tintAmount: root.tintAmount
        property real vignette: root.vignette
        property color tint: root.tint
        property vector2d shape: Qt.vector2d(width, height).times(1 / (0.42 * Math.max(1, Math.sqrt(width * width + height * height))))
        fragmentShader: "qrc:/amvon/mediaaudio/look.frag.qsb"
    }
}
