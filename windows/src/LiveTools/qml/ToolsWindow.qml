import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.LiveTools

/// All timers, props and macros, and everything about each of them.
Item {
    id: root
    readonly property string section: Tools.section
    readonly property var one: ({ timers: "timer", props: "prop", macros: "macro" })[section]
    readonly property string selected: Tools.selected
    /// Whoever types gives up the field first, so what was typed goes where it belongs.
    function pick(key) { list.forceActiveFocus(); Tools.selected = key }
    function add(button) { list.forceActiveFocus(); if (section === "props") adding.popup(button, 0, -adding.height - 4); else Tools.addHere() }
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        Segments {
            Layout.alignment: Qt.AlignHCenter; Layout.margins: DS.space.m
            items: [{ value: "timers", title: "Timers", symbol: "timer" }, { value: "props", title: "Props", symbol: "seal" }, { value: "macros", title: "Macros", symbol: "bolt" }]
            value: Tools.section; onPicked: v => { list.forceActiveFocus(); Tools.section = v }
        }
        Hairline { Layout.fillWidth: true }
        RowLayout {
            spacing: 0
            ColumnLayout {
                Layout.preferredWidth: 220; Layout.maximumWidth: 220; Layout.fillHeight: true; spacing: 0
                ListView {
                    id: list
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.s
                    model: Tools.entries; clip: true; spacing: 2; topMargin: DS.space.s; bottomMargin: DS.space.s
                    boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                    activeFocusOnTab: true
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: list }
                    function step(by) { let i = Tools.entries.indexOf(root.selected) + by; while (i >= 0 && i < count && Tools.entries.value(Tools.entries.keyAt(i), "kind") === "header") i += by; if (i >= 0 && i < count) { Tools.selected = Tools.entries.keyAt(i); positionViewAtIndex(i, ListView.Contain) } }
                    Keys.onUpPressed: step(-1)
                    Keys.onDownPressed: step(1)
                    Keys.onDeletePressed: if (root.selected) asking.remove(root.section, root.selected)
                    Keys.onPressed: e => { if (Qt.platform.os === "osx" && e.key === Qt.Key_Backspace && root.selected) { asking.remove(root.section, root.selected); e.accepted = true } }
                    delegate: Item {
                        id: entry
                        required property string key
                        required property string kind
                        required property string name
                        required property string detail
                        required property string symbol
                        required property var color
                        required property string collection
                        required property bool up
                        required property bool down
                        readonly property bool heading: kind === "header"
                        width: list.width - DS.space.s; height: heading ? DS.height.control + DS.space.m : detail ? 40 : DS.height.row
                        opacity: order.dragging ? 0.5 : 1
                        RowLayout {
                            visible: entry.heading
                            anchors { fill: parent; leftMargin: DS.space.m; topMargin: DS.space.m }
                            SectionLabel { text: entry.name }
                            IconButton { id: more; symbol: "ellipsis"; label: "Collection " + entry.name; onClicked: { collections.name = entry.name; collections.up = entry.up; collections.popup(more, 0, more.height + 4) } }
                        }
                        ListRow {
                            visible: !entry.heading
                            anchors.fill: parent
                            selected: entry.key === root.selected
                            Accessible.name: entry.name; Accessible.selected: selected
                            onClicked: root.pick(entry.key)
                            Symbol { Layout.rightMargin: 2; name: entry.symbol; size: 16; color: entry.color !== undefined && entry.color !== null ? entry.color : DS.ink3 }
                            ColumnLayout {
                                spacing: 1
                                Text { Layout.fillWidth: true; text: entry.name; font: DS.body; color: entry.key === root.selected ? DS.ink : DS.ink2; elide: Text.ElideRight }
                                Text { Layout.fillWidth: true; visible: text !== ""; text: entry.detail; font: DS.caption; color: DS.ink3; elide: Text.ElideRight }
                            }
                            TapHandler { acceptedButtons: Qt.RightButton; onTapped: { menu.entry = entry; menu.popup() } }
                        }
                        Reorder {
                            id: order
                            kind: "entry"; key: entry.key; movable: !entry.heading; rows: entry.heading ? null : Tools.entries
                            // Dropped on a heading it goes to the end of that collection.
                            onDropped: (k, before) => Tools.place(k, entry.collection, Tools.entries.value(before, "kind") === "header" ? "" : before)
                        }
                    }
                    footer: Item { width: list.width; height: 24; Reorder { kind: "entry"; movable: false; onDropped: k => Tools.place(k, Tools.entries.value(Tools.entries.keyAt(list.count - 1), "collection"), "") } }
                }
                Hairline { Layout.fillWidth: true }
                RowLayout {
                    Layout.margins: DS.space.s; spacing: DS.space.xs
                    IconButton { id: plus; symbol: "plus"; label: "Add " + root.one; onClicked: root.add(plus); NewPropMenu { id: adding; questions: asking } }
                    IconButton { symbol: "plus.square.on.square"; label: "Duplicate"; enabled: root.selected !== ""; onClicked: Tools.duplicate(Tools.section, root.selected) }
                    Item { Layout.fillWidth: true }
                    IconButton { symbol: "trash"; label: "Delete"; enabled: root.selected !== ""; onClicked: asking.remove(Tools.section, root.selected) }
                }
            }
            Hairline { vertical: true; Layout.fillHeight: true }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                Loader { anchors.fill: parent; active: root.selected !== ""; sourceComponent: root.section === "timers" ? timer : root.section === "props" ? prop : macro }
                EmptyState {
                    anchors.fill: parent; visible: root.selected === ""
                    symbol: ({ timers: "timer", props: "seal", macros: "bolt" })[root.section]; title: "No " + root.section + " yet"; hint: "Add the first one."
                    DSButton { visible: root.section === "props"; text: "Add text"; kind: "primary"; onClicked: Tools.newText() }
                    DSButton { visible: root.section === "props"; text: "Add picture…"; kind: "outline"; onClicked: adding.picture() }
                    DSButton { visible: root.section !== "props"; text: "Add " + root.one; kind: "primary"; onClicked: Tools.addHere() }
                }
            }
        }
    }
    Component { id: timer; TimerEditor { timer: root.selected; onTimerChanged: contentY = 0 } }
    Component { id: prop; PropEditor { prop: root.selected; questions: asking } }
    Component { id: macro; MacroEditor { macro: root.selected; questions: asking; onMacroChanged: contentY = 0 } }
    DSMenu {
        id: menu
        property var entry: null
        DSMenuItem { text: "Move up"; symbol: "arrow.up"; enabled: !!menu.entry && menu.entry.up; onTriggered: Tools.shift(menu.entry.key, -1) }
        DSMenuItem { text: "Move down"; symbol: "arrow.down"; enabled: !!menu.entry && menu.entry.down; onTriggered: Tools.shift(menu.entry.key, 1) }
        DSMenuSeparator {}
        DSMenuItem { text: "Duplicate"; symbol: "plus.square.on.square"; onTriggered: Tools.duplicate(Tools.section, menu.entry.key) }
        DSMenuItem { text: "Delete…"; symbol: "trash"; danger: true; onTriggered: asking.remove(Tools.section, menu.entry.key) }
    }
    DSMenu {
        id: collections
        property string name
        property bool up
        DSMenuItem { text: "Rename…"; symbol: "pencil"; onTriggered: { const old = collections.name; asking.name("Rename collection", old, "Rename", n => Tools.renameCollection(old, n)) } }
        DSMenuItem { text: "Move up"; symbol: "arrow.up"; enabled: collections.up; onTriggered: Tools.raiseCollection(collections.name) }
        DSMenuSeparator {}
        DSMenuItem { readonly property string home: collections.name && Tools.neighbour(collections.name); text: "Remove, and move its items to “" + home + "”"; symbol: "trash"; enabled: home !== ""; onTriggered: Tools.removeCollection(collections.name) }
    }
    Questions { id: asking }
    // Ctrl+Z in this window is about its lists, never about the open song.
    WindowUndo { undo: App.undo }
}
