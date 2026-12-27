import QtQuick
import Amvon.Design
import Amvon.MediaAudio

/// A running picture with round corners: an input, or what the inspector plays.
FeedView {
    id: root
    layer.enabled: true
    layer.effect: ShaderEffect { property size size: Qt.size(root.width, root.height); property real corner: DS.radius.m; fragmentShader: "qrc:/amvon/mediaaudio/round.frag.qsb" }
}
