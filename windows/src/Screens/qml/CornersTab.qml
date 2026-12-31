import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// Bends the picture to a wall that a projector meets at an angle.
ColumnLayout {
    id: root
    readonly property var page: Setup.screens
    readonly property var t: page.target
    spacing: DS.space.m
    RowLayout {
        Layout.fillWidth: true; spacing: DS.space.l
        Toggle { id: knob; checked: !!root.t.cornersEnabled; Accessible.name: "Move the corners"; onToggled: { root.page.put("cornersEnabled", checked); checked = Qt.binding(() => !!root.t.cornersEnabled) } }
        Text { text: "Move the corners"; font: DS.body; color: DS.ink; TapHandler { onTapped: root.page.put("cornersEnabled", !root.t.cornersEnabled) } }
        Text { Layout.fillWidth: true; text: "Drag them in the picture or type pixels inwards."; font: DS.small; color: DS.ink3; elide: Text.ElideRight; opacity: root.t.cornersEnabled ? 1 : 0 }
        DSButton { kind: "outline"; text: "Reset"; tip: "Straight corners"; enabled: !root.t.isStraight; onClicked: root.page.resetCorners() }
    }
    GridLayout {
        visible: !!root.t.cornersEnabled
        Layout.fillWidth: false
        columns: 2; columnSpacing: 2 * DS.space.xxl; rowSpacing: DS.space.l
        Repeater {
            model: [[0, "Top left"], [1, "Top right"], [3, "Bottom left"], [2, "Bottom right"]]
            ColumnLayout {
                id: corner
                required property var modelData
                readonly property int number: modelData[0]
                readonly property var value: (root.t.corners || [])[number] || ({ across: 0, down: 0 })
                spacing: DS.space.s
                SectionLabel { text: corner.modelData[1] }
                RowLayout {
                    spacing: DS.space.s
                    Text { text: "X"; font: DS.body; color: DS.ink3 }
                    NumberBox { implicitWidth: 64; label: corner.modelData[1] + ", across"; from: 0; to: root.t.mostAcross || 0; value: corner.value.across; onChanged: v => root.page.put("across" + corner.number, v) }
                    Text { Layout.leftMargin: DS.space.s; text: "Y"; font: DS.body; color: DS.ink3 }
                    NumberBox { implicitWidth: 64; label: corner.modelData[1] + ", down"; from: 0; to: root.t.mostDown || 0; value: corner.value.down; onChanged: v => root.page.put("down" + corner.number, v) }
                }
            }
        }
    }
}
