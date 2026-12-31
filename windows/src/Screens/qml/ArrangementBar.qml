import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// One output, or how several of them share the picture.
RowLayout {
    id: root
    property var screen
    readonly property string kind: screen.arrangement || "single"
    spacing: DS.space.l
    SetupChoice { implicitWidth: 160; label: "Arrangement"; name: "arrangement"; text: root.screen.arrangementTitle || "" }
    component Caption: Text { font: DS.body; color: DS.ink2 }
    RowLayout { visible: root.kind === "mirror"; spacing: DS.space.l; Caption { text: "Outputs" } Counter { label: "Outputs"; value: root.screen.count || 1; from: 1; to: 12; onPicked: v => Setup.screens.put("count", v) } }
    RowLayout {
        visible: root.kind === "grid"; spacing: DS.space.l
        Caption { text: "Columns" } Counter { label: "Columns"; value: root.screen.columns || 1; from: 1; to: 8; onPicked: v => Setup.screens.put("columns", v) }
        Caption { text: "Rows" } Counter { label: "Rows"; value: root.screen.rows || 1; from: 1; to: 8; onPicked: v => Setup.screens.put("rows", v) }
    }
    RowLayout {
        visible: root.kind === "blend"; spacing: DS.space.l
        Caption { text: "Projectors" } Counter { label: "Projectors"; value: root.screen.count || 2; from: 2; to: 8; onPicked: v => Setup.screens.put("count", v) }
        Caption { text: "Overlap" }
        SlimSlider { implicitWidth: 110; label: "Overlap"; from: 0; to: 0.5; value: root.screen.overlap || 0; onMoved: Setup.screens.put("overlap", value) }
        Text { text: Math.round((root.screen.overlap || 0) * 100) + " %"; font: DS.body; color: DS.ink3 }
    }
    Item { Layout.fillWidth: true }
}
