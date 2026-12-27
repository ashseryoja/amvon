import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// The colour popover: a field, hue, opacity, numbers, a pipette for the screen and colours used lately.
ColumnLayout {
    id: root
    property bool alpha: true
    property real h: 0
    property real s: 0
    property real v: 1
    property real a: 1
    readonly property color now: Qt.hsva(h, s, v, a)
    signal picked(color color)
    function start(c) { if (c.hsvHue >= 0) h = c.hsvHue; s = c.hsvSaturation; v = c.hsvValue; a = alpha ? c.a : 1 }
    function take(c) { if (c.hsvHue >= 0 && c.hsvSaturation > 0) h = c.hsvHue; s = c.hsvSaturation; v = c.hsvValue; picked(now) }
    function hex(c) { const t = x => Math.round(x * 255).toString(16).padStart(2, "0"); return (t(c.r) + t(c.g) + t(c.b)).toUpperCase() }
    spacing: DS.space.l
    width: 224
    Rectangle {
        Layout.fillWidth: true; implicitHeight: 130; radius: DS.radius.s; color: Qt.hsva(root.h, 1, 1, 1)
        Accessible.role: Accessible.Pane; Accessible.name: "Saturation and brightness"
        Rectangle { anchors.fill: parent; radius: DS.radius.s; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 1) } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) } } }
        Rectangle { anchors.fill: parent; radius: DS.radius.s; gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0) } GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 1) } } }
        Rectangle { x: root.s * parent.width - 7; y: (1 - root.v) * parent.height - 7; width: 14; height: 14; radius: 7; color: "transparent"; border.color: DS.ink; border.width: 2 }
        MouseArea { anchors.fill: parent; preventStealing: true; function at(m) { root.s = Math.max(0, Math.min(1, m.x / width)); root.v = 1 - Math.max(0, Math.min(1, m.y / height)); root.picked(root.now) } onPressed: m => at(m); onPositionChanged: m => at(m) }
    }
    Strip {
        Layout.fillWidth: true; label: "Hue"; value: root.h; onMoved: x => { root.h = x; root.picked(root.now) }
        stops: [ GradientStop { position: 0; color: Qt.hsva(0, 1, 1, 1) }, GradientStop { position: 1 / 6; color: Qt.hsva(1 / 6, 1, 1, 1) }, GradientStop { position: 2 / 6; color: Qt.hsva(2 / 6, 1, 1, 1) }, GradientStop { position: 3 / 6; color: Qt.hsva(3 / 6, 1, 1, 1) }, GradientStop { position: 4 / 6; color: Qt.hsva(4 / 6, 1, 1, 1) }, GradientStop { position: 5 / 6; color: Qt.hsva(5 / 6, 1, 1, 1) }, GradientStop { position: 1; color: Qt.hsva(0, 1, 1, 1) } ]
    }
    Strip {
        visible: root.alpha; Layout.fillWidth: true; label: "Opacity"; value: root.a; onMoved: x => { root.a = x; root.picked(root.now) }
        stops: [ GradientStop { position: 0; color: Qt.hsva(root.h, root.s, root.v, 0) }, GradientStop { position: 1; color: Qt.hsva(root.h, root.s, root.v, 1) } ]
    }
    RowLayout {
        spacing: DS.space.s
        TextBox {
            id: code
            Layout.fillWidth: true; implicitWidth: 72; Accessible.name: "Hex colour"
            readonly property string shown: root.hex(root.now)
            onShownChanged: if (!activeFocus) text = shown
            Component.onCompleted: text = shown
            onEditingFinished: { let t = text.trim().replace("#", ""); if (/^[0-9a-fA-F]{3}$/.test(t)) t = t.split("").map(x => x + x).join(""); if (/^[0-9a-fA-F]{6}$/.test(t)) root.take(Qt.color("#" + t)); text = root.hex(root.now) }
        }
        NumberField { visible: root.alpha; Layout.fillWidth: false; Layout.preferredWidth: 72; label: "Opacity"; value: root.a * 100; unit: "%"; from: 0; to: 100; decimals: 0; onChanged: x => { root.a = x / 100; root.picked(root.now) } }
        IconButton { symbol: "eyedropper"; label: "Pick from the screen"; onClicked: Eyedropper.pick(c => root.take(c)) }
    }
    Grid {
        columns: 7; columnSpacing: 4; rowSpacing: 4
        Repeater {
            model: Colors.basic.concat(Fonts.recentColors)
            Item {
                id: cell
                required property color modelData
                width: 28; height: 28
                Accessible.role: Accessible.Button; Accessible.name: "#" + root.hex(modelData)
                Swatch { anchors.centerIn: parent; size: 20; color: cell.modelData }
                HoverHandler { id: hover }
                TapHandler { onTapped: root.take(cell.modelData) }
                Tip { text: "#" + root.hex(cell.modelData); shown: hover.hovered }
            }
        }
    }
}
