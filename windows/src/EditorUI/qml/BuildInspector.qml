import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// How the selected objects come and go, and the order in which the slide builds up.
ColumnLayout {
    id: root
    required property var sheet
    readonly property var now: sheet.now
    readonly property bool hasObjects: now.count > 0
    spacing: DS.space.xl

    component Side: SwitchGroup {
        id: side
        ColumnLayout {
            spacing: DS.space.m
            SheetTransition { sheet: root.sheet; key: side.key + "Transition" }
            SheetChoice { label: "Start"; sheet: root.sheet; key: side.key + "Start"; items: [[0, "On click"], [1, "With the one before"], [2, "After the one before"], [3, "With the slide"]] }
            NumberField { sheet: root.sheet; key: side.key + "Delay"; caption: "Delay"; unit: "s"; from: 0; to: 600; step: 0.1; decimals: 2 }
        }
    }
    Remark { visible: !root.hasObjects; text: "Select an object to choose how it appears." }
    Side { visible: root.hasObjects; title: "Appear"; sheet: root.sheet; key: "appear" }
    Hairline { visible: root.hasObjects }
    Side { visible: root.hasObjects; title: "Disappear"; sheet: root.sheet; key: "disappear" }
    Hairline { visible: root.hasObjects }
    PropertyGroup {
        title: "Order"
        Remark { visible: list.count === 0; text: "Everything appears with the slide." }
        ListView {
            id: list
            Layout.fillWidth: true; implicitHeight: contentHeight
            interactive: false; spacing: 2
            model: root.sheet.steps
            footer: Item { width: list.width; height: list.count > 1 ? DS.space.m : 0; Reorder { kind: "step"; movable: false; onDropped: k => root.sheet.moveStep(k, "") } }
            delegate: ListRow {
                id: row
                required property int index
                required property string key
                required property int number
                required property string title
                required property bool isIn
                required property int start
                required property bool isSelected
                width: ListView.view.width
                selected: isSelected
                Accessible.name: number + ". " + title + (isIn ? " appears" : " disappears")
                onClicked: root.sheet.selectStep(index)
                Text { Layout.preferredWidth: 14; text: row.number; font: DS.caption; color: DS.ink4 }
                Symbol { name: row.isIn ? "arrow.right.to.line" : "arrow.left.to.line"; size: 13; color: DS.ink3 }
                Text { Layout.fillWidth: true; text: row.title; font: DS.body; color: row.inkColor; elide: Text.ElideRight }
                Symbol { name: ["cursorarrow.click", "equal", "arrow.turn.down.right", "rectangle.on.rectangle"][row.start]; size: 13; color: DS.ink3 }
                TapHandler { parent: row; acceptedButtons: Qt.RightButton; onTapped: menu.show([{ id: -1, title: "Move up", enabled: row.index > 0 }, { id: 1, title: "Move down", enabled: row.index < list.count - 1 }]) }
                ListMenu { id: menu; onChosen: id => root.sheet.moveStep(row.key, id === -1 ? list.model.keyAt(row.index - 1) : list.model.keyAt(row.index + 2)) }
                Reorder { parent: row; kind: "step"; key: row.key; rows: root.sheet.steps; onDropped: (k, before) => root.sheet.moveStep(k, before) }
            }
        }
    }
}
