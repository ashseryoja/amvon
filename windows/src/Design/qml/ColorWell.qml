import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

/// A colour to choose: click opens our own picker with a field, hue, opacity, numbers and recent colours. `onPicked: c => model.color = c`
AbstractButton {
    id: root
    property color color: "#ffffff"
    property bool withOpacity: true
    property string label: "Colour"
    signal picked(color color)
    implicitWidth: 34; implicitHeight: 24
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.name: label
    onClicked: { pop.start(); pop.open() }
    background: Item {
        Checker { anchors.fill: parent; anchors.margins: 1; radius: 7; visible: root.color.a < 1 }
        Rectangle { anchors.fill: parent; radius: 8; color: root.color; border.color: root.visualFocus || pop.visible ? "#ffffff" : DS.line2 }
    }
    Tip { text: root.label; shown: root.hovered && !pop.visible }
    Popover {
        id: pop
        property real h: 0
        property real s: 0
        property real v: 1
        property real a: 1
        readonly property color now: Qt.hsva(h, s, v, a)
        function start() { const c = root.color; if (c.hsvHue >= 0) h = c.hsvHue; s = c.hsvSaturation; v = c.hsvValue; a = c.a }
        function send() { root.picked(now) }
        function take(c) { if (c.hsvHue >= 0) h = c.hsvHue; s = c.hsvSaturation; v = c.hsvValue; send() }
        onClosed: Fonts.remember(root.color)
        padding: DS.space.l
        contentItem: ColumnLayout {
            spacing: DS.space.l
            Rectangle {
                implicitWidth: 220; implicitHeight: 140; radius: 8; color: Qt.hsva(pop.h, 1, 1, 1)
                Rectangle { anchors.fill: parent; radius: 8; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "#ffffffff" } GradientStop { position: 1; color: "#00ffffff" } } }
                Rectangle { anchors.fill: parent; radius: 8; gradient: Gradient { GradientStop { position: 0; color: "#00000000" } GradientStop { position: 1; color: "#ff000000" } } }
                Rectangle { x: pop.s * parent.width - 7; y: (1 - pop.v) * parent.height - 7; width: 14; height: 14; radius: 7; color: "transparent"; border.color: "#ffffff"; border.width: 2 }
                MouseArea { anchors.fill: parent; preventStealing: true; function at(m) { pop.s = Math.max(0, Math.min(1, m.x / width)); pop.v = 1 - Math.max(0, Math.min(1, m.y / height)); pop.send() } onPressed: m => at(m); onPositionChanged: m => at(m) }
            }
            Slider {
                id: hue
                Layout.fillWidth: true; implicitHeight: 14; padding: 0; value: pop.h; onMoved: { pop.h = value; pop.send() }
                Accessible.name: "Hue"
                background: Rectangle { radius: 7; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "#ff0000" } GradientStop { position: 0.167; color: "#ffff00" } GradientStop { position: 0.333; color: "#00ff00" } GradientStop { position: 0.5; color: "#00ffff" } GradientStop { position: 0.667; color: "#0000ff" } GradientStop { position: 0.833; color: "#ff00ff" } GradientStop { position: 1; color: "#ff0000" } } }
                handle: Rectangle { x: hue.visualPosition * (hue.width - 14); width: 14; height: 14; radius: 7; color: "transparent"; border.color: "#ffffff"; border.width: 2 }
            }
            Field { visible: root.withOpacity; title: "Opacity"; SlimSlider { label: "Opacity"; value: pop.a; onMoved: { pop.a = value; pop.send() } } }
            RowLayout {
                spacing: DS.space.s
                TextBox {
                    Layout.preferredWidth: 92; Accessible.name: "Hex"
                    function hex(c) { const t = x => Math.round(x * 255).toString(16).padStart(2, "0"); return "#" + t(c.r) + t(c.g) + t(c.b) }
                    text: hex(pop.now)
                    onEditingFinished: { const t = text.trim().replace("#", ""); if (/^[0-9a-fA-F]{6}$/.test(t)) pop.take(Qt.color("#" + t)); else text = Qt.binding(() => hex(pop.now)) }
                }
                Item { Layout.fillWidth: true }
                Repeater { model: Fonts.recentColors; Rectangle { required property color modelData; width: 18; height: 18; radius: 9; color: modelData; border.color: DS.line2; TapHandler { onTapped: pop.take(modelData) } } }
            }
        }
    }
}
