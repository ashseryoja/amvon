import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Position and size of a box as numbers. `onPut: (field, value) => …` with x, y, width, height.
GridLayout {
    id: root
    property var frame: ({})
    signal put(string field, real value)
    columns: 4; columnSpacing: DS.space.s; rowSpacing: DS.space.s
    Repeater {
        model: [["X", "Left", "x"], ["Y", "Top", "y"], ["W", "Width", "width"], ["H", "Height", "height"]]
        RowLayout {
            id: one
            required property var modelData
            Layout.columnSpan: 2; Layout.fillWidth: true; spacing: DS.space.s
            Text { Layout.preferredWidth: 12; text: one.modelData[0]; font: DS.caption; color: DS.ink3; horizontalAlignment: Text.AlignHCenter }
            NumberBox { Layout.preferredWidth: 78; label: one.modelData[1]; from: one.modelData[2] === "width" || one.modelData[2] === "height" ? 1 : -20000; to: 20000; value: root.frame[one.modelData[2]] || 0; onChanged: v => root.put(one.modelData[2], v) }
        }
    }
}
