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
            TransitionChoice { sheet: root.sheet; key: side.key + "Transition" }
            Choice { label: "Start"; sheet: root.sheet; key: side.key + "Start"; options: [[0, "On click"], [1, "With the one before"], [2, "After the one before"], [3, "With the slide"]] }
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
        ReorderList {
            id: list
            Layout.fillWidth: true
            model: root.sheet.steps
            onMoved: (id, before) => root.sheet.moveStep(id, before)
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
                ReorderDrag { on: row }
                Text { Layout.preferredWidth: 14; text: row.number; font: DS.caption; color: DS.ink4 }
                Symbol { name: row.isIn ? "arrow.right.to.line" : "arrow.left.to.line"; size: 13; color: DS.ink3 }
                Text { Layout.fillWidth: true; text: row.title; font: DS.body; color: row.inkColor; elide: Text.ElideRight }
                Symbol { name: ["cursorarrow.click", "equal", "arrow.turn.down.right", "rectangle.on.rectangle"][row.start]; size: 13; color: DS.ink3 }
                TapHandler { parent: row; acceptedButtons: Qt.RightButton; onTapped: menu.show([{ id: -1, title: "Move up", enabled: row.index > 0 }, { id: 1, title: "Move down", enabled: row.index < list.count - 1 }]) }
                CommandMenu { id: menu; onChosen: id => root.sheet.moveStep(row.key, id === "-1" ? list.model.keyAt(row.index - 1) : list.model.keyAt(row.index + 2)) }
            }
        }
    }
}
