import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Slider with its value, which can also be typed. A double click on the name goes back to the usual value.
RowLayout {
    id: root
    property string title
    property real value
    property real from: 0
    property real to: 1
    property real neutral: 0
    property string unit
    property real factor: 1
    property int decimals: 0
    signal changed(real value)
    Layout.fillWidth: true
    Layout.minimumHeight: DS.height.control
    spacing: DS.space.m
    Text {
        Layout.preferredWidth: 104; text: root.title; font: DS.body; color: DS.ink2; elide: Text.ElideRight
        HoverHandler { id: over }
        TapHandler { onDoubleTapped: root.changed(root.neutral) }
        Tip { text: "Double-click to reset"; shown: over.hovered }
    }
    SlimSlider { id: slider; Layout.fillWidth: true; label: root.title; from: root.from; to: root.to; onMoved: root.changed(value); Binding on value { value: root.value; when: !slider.pressed } }
    NumberBox { small: true; label: root.title; from: root.from * root.factor; to: root.to * root.factor; value: root.value * root.factor; step: root.decimals > 0 ? 0.1 : 1; decimals: root.decimals; unit: root.unit; onChanged: v => root.changed(v / root.factor) }
}
