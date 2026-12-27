import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

/// Format and colours of a timer.
ColumnLayout {
    id: root
    required property StyleEdit edit
    property bool hasEnd: true
    property bool overruns: true
    property bool isNarrow: false
    Layout.fillWidth: true
    spacing: DS.space.m
    Field { title: "Format"; Select { Layout.preferredWidth: root.isNarrow ? 216 : 260; Accessible.description: "Format"; items: root.edit.formats; value: root.edit.format; onPicked: v => root.edit.format = v } }
    Repeater {
        model: root.hasEnd ? root.edit.warnings.length : 0
        Field {
            id: line
            required property int index
            readonly property var warning: root.edit.warnings[index] || { seconds: 0, color: "#ffffff" }
            title: index === 0 ? "Colour at" : "Then at"
            LengthField { label: "Time left"; value: line.warning.seconds; onTaken: v => root.edit.setWarningTime(line.index, v) }
            ColorWell { label: "Colour"; color: line.warning.color; onPicked: c => root.edit.setWarningColor(line.index, c) }
            IconButton { symbol: "minus"; label: "Remove this colour change"; onClicked: root.edit.removeWarning(line.index) }
        }
    }
    DSButton { visible: root.hasEnd && root.edit.warnings.length < 4; text: "Add colour change"; symbol: "plus"; onClicked: root.edit.addWarning() }
    Field {
        visible: root.hasEnd && root.overruns; title: "Past the end"
        ColorWell { visible: root.edit.colorsOverrun; label: "Colour past the end"; color: root.edit.overrunColor; onPicked: c => root.edit.overrunColor = c }
        Toggle { Accessible.name: "Colour past the end"; checked: root.edit.colorsOverrun; onToggled: root.edit.colorsOverrun = checked }
    }
}
