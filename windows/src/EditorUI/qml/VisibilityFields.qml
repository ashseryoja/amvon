import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// When the object is seen on air.
PropertyGroup {
    id: root
    property var sheet
    readonly property var list: sheet.now.conditions || []
    // The numbers of `ProVisibility`.
    readonly property var playing: [[2, "is running"], [3, "is stopped"], [0, "has time left"], [1, "has ended"]]
    readonly property var looping: playing.concat([[4, "repeats"], [5, "does not repeat"]])
    function change(c) { sheet.set("conditions", c) }
    function add(kind) {
        const l = kind === 0 ? sheet.menu("objects") : kind === 1 ? sheet.menu("timers") : []
        change(l.length ? { add: kind, id: l[0].id, name: l[0].title } : { add: kind })
    }
    title: "Show only when"
    extra: IconButton {
        id: plus
        symbol: "plus"; label: "Add a condition"; size: 28
        onClicked: menu.show([{ id: 0, title: "Object has text", enabled: root.sheet.menu("objects").length > 0 }, { id: 1, title: "Timer", enabled: root.sheet.menu("timers").length > 0 }, { id: 2, title: "Video" }, { id: 3, title: "Audio" }, { id: 4, title: "Recording" }, { id: 5, title: "Video input" }], plus)
        ListMenu { id: menu; onChosen: id => root.add(Number(id)) }
    }
    SheetChoice { visible: root.list.length > 1; label: "How conditions combine"; sheet: root.sheet; key: "conditionMode"; items: [[0, "All of these are true"], [1, "Any of these is true"], [2, "None of these is true"]] }
    Repeater {
        model: root.list
        RowLayout {
            id: row
            required property var modelData
            required property int index
            readonly property int kind: modelData.kind
            readonly property var inputs: kind === 5 ? root.sheet.menu("inputs") : []
            spacing: DS.space.xs
            MenuButton {
                Layout.fillWidth: true; implicitWidth: 72
                visible: row.kind < 2; Layout.preferredWidth: 10
                label: row.kind === 0 ? "Object" : "Timer"; text: row.modelData.name || ""
                entries: () => root.sheet.menu(row.kind === 0 ? "objects" : "timers")
                onChosen: id => { for (const i of entries()) if (i.id === id) root.change({ row: row.index, id: id, name: i.title }) }
            }
            Text { visible: row.kind === 2 || row.kind === 3 || row.kind === 4 || row.kind === 6; Layout.fillWidth: true; Layout.preferredWidth: 10; text: ["", "", "Video", "Audio", "Recording", "", "Condition from another program"][row.kind]; font: DS.body; color: DS.ink2; elide: Text.ElideRight }
            SheetChoice { visible: row.kind === 5; Layout.preferredWidth: 10; label: "Video input"; value: row.modelData.index; items: Array.from({ length: Math.max(row.modelData.index + 1, row.inputs.length, 1) }, (_, i) => [i, row.inputs[i] ? row.inputs[i].title : "Input " + (i + 1)]); onPicked: v => root.change({ row: row.index, index: v }) }
            SheetChoice { visible: row.kind >= 1 && row.kind <= 3; Layout.preferredWidth: 10; label: "State"; value: row.modelData.playing; items: row.kind === 1 ? root.playing : root.looping; onPicked: v => root.change({ row: row.index, playing: v }) }
            SheetChoice { visible: row.kind === 0 || row.kind === 4 || row.kind === 5; Layout.preferredWidth: 10; label: "State"; value: row.modelData.on; items: row.kind === 0 ? [[true, "has text"], [false, "is empty"]] : row.kind === 4 ? [[true, "is on"], [false, "is off"]] : [[true, "is on air"], [false, "is not on air"]]; onPicked: v => root.change({ row: row.index, on: v }) }
            IconButton { symbol: "minus"; label: "Remove this condition"; size: 28; onClicked: root.change({ row: row.index, remove: true }) }
        }
    }
}
