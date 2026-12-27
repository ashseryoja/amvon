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
    Choice { implicitWidth: 160; label: "Arrangement"; name: "arrangement"; current: root.screen.arrangementTitle || "" }
    component Caption: Text { font: DS.body; color: DS.ink2 }
    component Counter: RowLayout {
        id: counter
        property string field
        property int value: 1
        property int from: 1
        property int to: 12
        spacing: 0
        IconButton { symbol: "minus"; label: "Fewer"; enabled: counter.value > counter.from; onClicked: Setup.screens.put(counter.field, counter.value - 1) }
        Text { Layout.minimumWidth: 18; horizontalAlignment: Text.AlignHCenter; text: counter.value; font: DS.body; color: DS.ink }
        IconButton { symbol: "plus"; label: "More"; enabled: counter.value < counter.to; onClicked: Setup.screens.put(counter.field, counter.value + 1) }
    }
    RowLayout { visible: root.kind === "mirror"; spacing: DS.space.l; Caption { text: "Outputs" } Counter { field: "count"; value: root.screen.count || 1 } }
    RowLayout {
        visible: root.kind === "grid"; spacing: DS.space.l
        Caption { text: "Columns" } Counter { field: "columns"; value: root.screen.columns || 1; to: 8 }
        Caption { text: "Rows" } Counter { field: "rows"; value: root.screen.rows || 1; to: 8 }
    }
    RowLayout {
        visible: root.kind === "blend"; spacing: DS.space.l
        Caption { text: "Projectors" } Counter { field: "count"; value: root.screen.count || 2; from: 2; to: 8 }
        Caption { text: "Overlap" }
        SlimSlider { implicitWidth: 110; label: "Overlap"; from: 0; to: 0.5; value: root.screen.overlap || 0; onMoved: Setup.screens.put("overlap", value) }
        Text { text: Math.round((root.screen.overlap || 0) * 100) + " %"; font: DS.body; color: DS.ink3 }
    }
    Item { Layout.fillWidth: true }
}
