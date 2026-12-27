import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

/// The symbol of a macro, from the drawings the program has.
DSButton {
    id: root
    property string value
    property color ink: DS.ink
    signal picked(string name)
    kind: "outline"
    Accessible.name: "Symbol"; Accessible.description: value
    onClicked: { grid.active = true; grid.item.start() }
    contentItem: Item {
        implicitWidth: face.implicitWidth
        Row {
            id: face
            anchors.centerIn: parent; spacing: DS.space.m
            Symbol { anchors.verticalCenter: parent.verticalCenter; name: Tools.symbol(root.value); size: 16; color: root.ink }
            Text { anchors.verticalCenter: parent.verticalCenter; text: "Change…"; font: DS.strong; color: DS.ink }
        }
    }
    implicitWidth: face.implicitWidth + 28
    Loader {
        id: grid
        active: false
        sourceComponent: Popover {
            id: pop
            function start() { field.text = ""; open(); field.forceActiveFocus() }
            anchor: root; padding: DS.space.l
            contentItem: ColumnLayout {
                spacing: DS.space.m
                TextBox { id: field; Layout.fillWidth: true; symbol: "magnifyingglass"; placeholderText: "Search by name"; onAccepted: if (cells.count === 1) { root.picked(cells.model[0]); pop.close() } }
                GridView {
                    id: cells
                    readonly property string words: field.text.trim().toLowerCase()
                    Layout.preferredWidth: 8 * cellWidth; Layout.preferredHeight: 260
                    cellWidth: DS.height.row + DS.space.xs; cellHeight: cellWidth; clip: true
                    boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                    model: Tools.symbols.filter(s => s.includes(words))
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: cells }
                    delegate: IconButton { required property string modelData; symbol: modelData; label: modelData; size: DS.height.row; active: modelData === root.value; onClicked: { root.picked(modelData); pop.close() } }
                    Text { anchors.centerIn: parent; visible: cells.count === 0; text: "No symbol has this name"; font: DS.small; color: DS.ink3 }
                }
            }
        }
    }
}
