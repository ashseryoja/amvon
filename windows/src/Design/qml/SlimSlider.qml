import QtQuick
import QtQuick.Controls.Basic

/// A thin slider without ticks. `onMoved: model.volume = value`. A double click returns to `resetValue` when there is one.
Slider {
    id: root
    property string label
    property var resetValue: undefined
    implicitHeight: 18
    implicitWidth: 120
    padding: 0
    focusPolicy: Qt.TabFocus
    stepSize: 0
    Accessible.name: label
    background: Item {
        Rectangle { y: (parent.height - 3) / 2; width: parent.width; height: 3; radius: 1.5; color: DS.line2 }
        Rectangle { y: (parent.height - 3) / 2; width: root.handle.x + 6; height: 3; radius: 1.5; color: "#ffffff" }
    }
    handle: Rectangle {
        x: root.visualPosition * (root.width - width); y: (root.height - height) / 2
        width: 12; height: 12; radius: 6; color: "#ffffff"
        border.color: DS.line3; border.width: root.visualFocus ? 2 : 0
        scale: root.pressed ? 1.2 : 1
        Behavior on scale { NumberAnimation { duration: DS.quick } }
    }
    TapHandler { enabled: root.resetValue !== undefined; onDoubleTapped: { root.value = root.resetValue; root.moved() } }
}
