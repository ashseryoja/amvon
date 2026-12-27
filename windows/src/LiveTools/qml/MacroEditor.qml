import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.LiveTools

ScrollColumn {
    id: root
    property alias macro: edited.macro
    required property Questions questions
    MacroEdit { id: edited }
    ColumnLayout {
        Layout.maximumWidth: 560 - 2 * DS.space.xl; Layout.alignment: Qt.AlignHCenter
        spacing: DS.space.m
        RowLayout {
            spacing: DS.space.m
            TextBox { Layout.fillWidth: true; placeholderText: "Name"; Accessible.name: "Name"; text: edited.name; onTextEdited: edited.name = text }
            DSButton { text: "Run"; symbol: "play.fill"; kind: "outline"; enabled: edited.steps.count > 0; onClicked: Tools.runMacro(edited.macro) }
        }
        Field { title: "Collection"; CollectionChoice { Layout.preferredWidth: 200; collection: edited.collection; known: Tools.macroCollections; questions: root.questions; onTaken: c => edited.collection = c } }
        Field {
            title: "Symbol and colour"
            SymbolChoice { value: edited.symbol; ink: edited.color; onPicked: s => edited.symbol = s }
            ColorWell { label: "Colour"; color: edited.color; onPicked: c => edited.color = c }
        }
        Field { title: "Shortcut"; ShortcutBox { implicitWidth: 200; value: edited.shortcut; user: s => Tools.shortcutUser(s, edited.macro); onRecorded: s => edited.shortcut = s } }
        RowLayout {
            Layout.topMargin: DS.space.l
            SectionLabel { text: "Steps, from top to bottom" }
            DSButton {
                id: plus
                text: "Add step"; symbol: "plus"
                onClicked: { choices.model = lines(edited.choices()); adding.popup(plus, plus.width - adding.width, plus.height + 4) }
                function lines(groups) { const r = []; for (const g of groups) { r.push({ heading: true, title: g.title }); for (const k of g.kinds) r.push(k) } return r }
                DSMenu {
                    id: adding
                    minimumWidth: 240
                    Instantiator {
                        id: choices
                        model: []
                        delegate: DSMenuItem {
                            required property var modelData
                            readonly property bool heading: modelData.heading === true
                            text: modelData.title; symbol: modelData.symbol || ""; enabled: !heading && modelData.enabled
                            font: heading ? DS.caption : DS.body; opacity: enabled ? 1 : heading ? 0.58 : 0.35
                            onTriggered: edited.add(modelData.kind)
                        }
                        onObjectAdded: (i, o) => adding.insertItem(i, o)
                        onObjectRemoved: (i, o) => adding.removeItem(o)
                    }
                }
            }
        }
        Text { visible: edited.steps.count === 0; Layout.fillWidth: true; text: "Add what this macro should do. Slides that use it run it too."; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
        Warning { visible: edited.leadsBack; symbol: "arrow.triangle.2.circlepath"; text: "This macro leads back to itself. The repeat is skipped." }
        Repeater {
            model: edited.steps
            ColumnLayout {
                id: line
                required property int index
                required property string key
                required property string title
                required property string symbol
                required property var fields
                required property var extras
                required property string problem
                required property string summary
                Layout.fillWidth: true
                spacing: DS.space.m
                opacity: order.dragging ? 0.5 : 1
                Accessible.role: Accessible.Grouping; Accessible.name: "Step " + (index + 1) + ", " + summary
                Hairline { visible: line.index > 0; Layout.fillWidth: true }
                Item {
                    Layout.fillWidth: true; implicitHeight: body.implicitHeight
                    ColumnLayout {
                        id: body
                        width: parent.width; spacing: DS.space.s
                        RowLayout {
                            spacing: DS.space.m
                            Text { Layout.preferredWidth: 16; horizontalAlignment: Text.AlignHCenter; text: line.index + 1; font: DS.caption; color: DS.ink3 }
                            Symbol { Layout.leftMargin: 2; Layout.rightMargin: 2; name: line.symbol; size: 16; color: DS.ink2 }
                            Text { text: line.title; font: DS.body; color: DS.ink }
                            Item { Layout.fillWidth: true; Layout.minimumWidth: DS.space.s }
                            RowLayout {
                                spacing: DS.space.s; Layout.maximumWidth: 300; Layout.fillWidth: grows; Layout.preferredWidth: grows ? 300 : -1
                                readonly property bool grows: line.fields.some(f => ["choice", "media", "presentation"].includes(f.type))
                                Repeater { model: line.fields.length; StepField { required property int index; edit: edited; questions: root.questions; step: line.key; field: line.fields[index] || ({}) } }
                            }
                            IconButton {
                                id: more
                                symbol: "ellipsis"; label: "Step " + (line.index + 1) + " options"
                                onClicked: { menu.step = line; menu.popup(more, 0, more.height + 4) }
                            }
                        }
                        RowLayout {
                            visible: line.extras.length > 0; Layout.leftMargin: 52; spacing: DS.space.s
                            Repeater { model: line.extras.length; StepField { required property int index; edit: edited; questions: root.questions; step: line.key; field: line.extras[index] || ({}) } }
                            Item { visible: !line.extras.some(f => ["choice", "bytes"].includes(f.type)); Layout.fillWidth: true }
                        }
                        Warning { visible: line.problem !== ""; Layout.leftMargin: 52; text: "This step will be skipped: " + line.problem }
                    }
                    Reorder { id: order; kind: "step"; key: line.key; onDropped: k => edited.move(k, line.key) }
                }
            }
        }
        Item { visible: edited.steps.count > 1; Layout.fillWidth: true; implicitHeight: 24; Reorder { kind: "step"; movable: false; onDropped: k => edited.move(k, "") } }
    }
    DSMenu {
        id: menu
        property var step: ({ index: 0, key: "" })
        DSMenuItem { text: "Run this step"; symbol: "play"; onTriggered: edited.runStep(menu.step.key) }
        DSMenuSeparator {}
        DSMenuItem { text: "Move up"; symbol: "arrow.up"; enabled: !!menu.step && menu.step.index > 0; onTriggered: edited.shift(menu.step.key, -1) }
        DSMenuItem { text: "Move down"; symbol: "arrow.down"; enabled: !!menu.step && menu.step.index < edited.steps.count - 1; onTriggered: edited.shift(menu.step.key, 1) }
        DSMenuItem { text: "Duplicate"; symbol: "plus.square.on.square"; onTriggered: edited.copy(menu.step.key) }
        DSMenuSeparator {}
        DSMenuItem { text: "Remove"; symbol: "trash"; danger: true; onTriggered: edited.remove(menu.step.key) }
    }
}
