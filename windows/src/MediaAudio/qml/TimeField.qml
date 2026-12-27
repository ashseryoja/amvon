import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.MediaAudio

/// A time that can be typed as seconds or as minutes and seconds.
TextField {
    id: root
    property string label
    property real value
    signal changed(real value)
    implicitWidth: 74; implicitHeight: 28
    padding: 0
    horizontalAlignment: TextInput.AlignHCenter; verticalAlignment: TextInput.AlignVCenter
    font: Qt.font({ family: DS.small.family, pixelSize: DS.small.pixelSize, features: { "tnum": 1 } })
    color: DS.ink; selectionColor: "#ffffff"; selectedTextColor: "#000000"; selectByMouse: true
    Accessible.name: label
    Binding { target: root; property: "text"; value: Media.exact(root.value); when: !root.activeFocus; restoreMode: Binding.RestoreNone }
    onActiveFocusChanged: if (activeFocus) selectAll()
    onEditingFinished: { const v = Media.read(text); if (!isNaN(v) && v !== value) changed(v); text = Media.exact(value) }
    background: Rectangle { radius: DS.radius.s; color: DS.well; border.color: root.activeFocus ? DS.line3 : DS.line }
    Tip { text: root.label; shown: root.hovered && !root.activeFocus }
    ContextMenu.menu: TextMenu { field: root }
}
