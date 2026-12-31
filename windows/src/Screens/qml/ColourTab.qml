import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// Colour correction of one output.
Columns {
    id: root
    readonly property var t: Setup.screens.target
    component Level: Field {
        id: level
        property string field
        property real from: -1
        SlimSlider { implicitWidth: 150; label: level.title; from: level.from; to: 1; resetValue: 0; value: root.t[level.field] || 0; onMoved: Setup.screens.put(level.field, value) }
        NumberBox { implicitWidth: 50; label: level.title + " in percent"; from: level.from * 100; to: 100; value: Math.round((root.t[level.field] || 0) * 100); onChanged: v => Setup.screens.put(level.field, v / 100) }
    }
    first: [Level { title: "Red"; field: "red" }, Level { title: "Green"; field: "green" }, Level { title: "Blue"; field: "blue" }]
    second: [
        Level { title: "Midtones"; field: "gamma" }, Level { title: "Black level"; field: "black"; from: 0 },
        DSButton { Layout.alignment: Qt.AlignRight; kind: "outline"; text: "Reset"; tip: "Colours as they are on the slides"; enabled: !root.t.isPlain; onClicked: Setup.screens.resetColours() }
    ]
}
