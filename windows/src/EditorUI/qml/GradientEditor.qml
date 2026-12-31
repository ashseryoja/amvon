import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Colours along a line. `gradient`: {kind, angle, stops: [{color, position}]}; changes go out as maps the property sheet understands.
ColumnLayout {
    id: root
    property var sheet
    property string key
    readonly property var gradient: sheet.now[key] || { kind: 0, angle: 0, stops: [] }
    readonly property var stops: gradient.stops
    property int picked: 0
    readonly property int at: Math.min(picked, Math.max(0, stops.length - 1))
    readonly property var one: stops[at]
    function change(c) { sheet.set(key, c) }
    function part(x) { return Math.round(Math.max(0, Math.min(1, (x - 8) / (bar.width - 16))) * 100) / 100 }
    Layout.fillWidth: true
    spacing: DS.space.m
    RowLayout {
        spacing: DS.space.s
        SheetChoice { Layout.preferredWidth: 10; label: "Gradient type"; value: root.gradient.kind; items: [[0, "Linear"], [1, "Radial"], [2, "Angular"]]; onPicked: v => root.change({ kind: v }) }
        NumberField { Layout.preferredWidth: 10; visible: root.gradient.kind !== 1; caption: "Angle"; value: root.gradient.angle; unit: "°"; from: 0; to: 360; decimals: 0; onChanged: v => root.change({ angle: v }) }
    }
    Item {
        id: bar
        Layout.fillWidth: true; implicitHeight: 36
        Canvas {
            id: line
            x: 2; width: parent.width - 4; height: 16
            property var stops: root.stops
            onStopsChanged: requestPaint()
            onPaint: {
                const c = getContext("2d"), g = c.createLinearGradient(6, 0, width - 6, 0)
                for (const s of [...stops].sort((a, b) => a.position - b.position)) g.addColorStop(Math.max(0, Math.min(1, s.position)), s.color)
                c.reset(); c.beginPath(); c.roundedRect(0.5, 0.5, width - 1, height - 1, 7.5, 7.5); c.fillStyle = g; c.fill(); c.strokeStyle = DS.line2; c.stroke()
            }
            MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: m => { root.picked = root.stops.length; root.change({ add: root.part(m.x + 2) }) } Tip { text: "Click to add a colour"; shown: parent.containsMouse } }
        }
        Repeater {
            // By number, so that a knob stays under the mouse while its colour moves.
            model: root.stops.length
            Rectangle {
                id: knob
                required property int index
                readonly property var stop: root.stops[index] || { color: DS.ink, position: 0 }
                x: Math.max(0, Math.min(1, stop.position)) * (bar.width - 16); y: 18
                width: 16; height: 16; radius: 8; color: stop.color; border.color: DS.ink; border.width: index === root.at ? 3 : 1.5
                Accessible.role: Accessible.Button; Accessible.name: "Colour " + (index + 1) + " at " + Math.round(stop.position * 100) + " percent"
                MouseArea { anchors.fill: parent; preventStealing: true; property real start; onPressed: m => { root.picked = knob.index; start = mapToItem(bar, m.x, 0).x } onPositionChanged: m => { const x = mapToItem(bar, m.x, 0).x; if (Math.abs(x - start) > 2) root.change({ stop: knob.index, position: root.part(x) }) } }
            }
        }
    }
    RowLayout {
        visible: root.one !== undefined
        spacing: DS.space.s
        SheetColor { label: "Colour of this stop"; color: root.one ? root.one.color : undefined; onPicked: c => root.change({ stop: root.at, color: c }) }
        NumberField { caption: "At"; label: "Position"; value: root.one ? root.one.position * 100 : undefined; unit: "%"; from: 0; to: 100; decimals: 0; onChanged: v => root.change({ stop: root.at, position: v / 100 }) }
        IconButton { symbol: "arrow.left.arrow.right"; label: "Reverse colours"; onClicked: root.change({ reverse: true }) }
        IconButton { symbol: "minus"; label: "Remove this colour"; enabled: root.stops.length > 2; onClicked: { root.change({ stop: root.at, remove: true }); root.picked = 0 } }
    }
}
