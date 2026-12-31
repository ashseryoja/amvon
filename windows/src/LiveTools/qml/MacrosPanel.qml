import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.LiveTools

Item {
    id: root
    property string flash
    Connections { target: Tools; function onMacroStarted(id) { root.flash = id; dark.restart() } }
    Timer { id: dark; interval: 600; onTriggered: root.flash = "" }
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        PanelHeader {
            title: "Macros"
            IconButton { symbol: Tools.macrosAsList ? "square.grid.2x2" : "list.bullet"; label: Tools.macrosAsList ? "Show as tiles" : "Show as list"; onClicked: Tools.macrosAsList = !Tools.macrosAsList }
            IconButton { symbol: "plus"; label: "Add macro"; onClicked: Tools.newMacro(Tools.macroCollection) }
        }
        EmptyState {
            visible: Tools.macroCount === 0; Layout.fillWidth: true; Layout.fillHeight: true
            symbol: "bolt"; title: "No macros yet"; hint: "One click for several things: lights, look, timer. Slides can run them too."
            DSButton { text: "Add macro"; kind: "primary"; onClicked: Tools.newMacro() }
        }
        RowLayout {
            visible: Tools.macroCount > 0 && (filter.visible || search.visible)
            Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.m; spacing: DS.space.s
            CollectionFilter { id: filter; visible: names.length > 1; Layout.fillWidth: true; Layout.preferredWidth: 1; names: Tools.macroCollections; value: Tools.macroCollection; onPicked: v => Tools.macroCollection = v }
            SearchBox { capsule: true; id: search; visible: Tools.macroCount > 12; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: "Filter"; onTextEdited: Tools.macroSearch = text; onVisibleChanged: if (!visible) { text = ""; Tools.macroSearch = "" } }
        }
        Loader { Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: Tools.macrosAsList ? DS.space.s : DS.space.m; active: Tools.macroCount > 0; visible: active; sourceComponent: Tools.macrosAsList ? rows : tiles }
    }
    component MacroButton: AbstractButton {
        id: button
        required property string key
        required property string name
        required property string symbol
        required property color color
        required property string shortcut
        property bool upright: false
        readonly property bool lit: root.flash === key
        opacity: order.dragging ? 0.5 : 1
        focusPolicy: Qt.TabFocus
        Accessible.name: "Run " + name
        onClicked: Tools.runMacro(key)
        Tip { text: "Run " + button.name; key: button.shortcut; shown: button.hovered && !button.down }
        TapHandler { acceptedButtons: Qt.RightButton; onTapped: { menu.key = button.key; menu.popup() } }
        Reorder { id: order; kind: "macro"; key: button.key; upright: button.upright; rows: Tools.macros; onDropped: (k, before) => Tools.move("macros", k, before) }
    }
    Component {
        id: tiles
        GridView {
            id: grid
            model: Tools.macros; clip: true; topMargin: DS.space.m
            boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            readonly property int columns: Math.max(1, Math.floor(width / (90 + DS.space.m)))
            cellWidth: Math.floor(width / columns); cellHeight: 76 + DS.space.m
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: grid }
            delegate: MacroButton {
                id: tile
                width: grid.cellWidth - DS.space.m; height: grid.cellHeight - DS.space.m; upright: true
                contentItem: Card {
                    selected: tile.lit
                    ColumnLayout {
                        anchors { fill: parent; margins: DS.space.m }
                        spacing: DS.space.s
                        Symbol { Layout.alignment: Qt.AlignHCenter; name: tile.symbol; size: 22; color: tile.color }
                        Text { Layout.fillWidth: true; Layout.fillHeight: true; text: tile.name; font: DS.small; color: DS.ink; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    }
                }
                background: Rectangle { radius: DS.radius.m; color: tile.hovered ? DS.hover : "transparent"; border.color: DS.line3; border.width: tile.visualFocus ? 2 : 0 }
            }
            footer: Item { width: grid.width; height: 24; Reorder { kind: "macro"; movable: false; onDropped: k => Tools.move("macros", k, "") } }
        }
    }
    Component {
        id: rows
        ListView {
            id: list
            model: Tools.macros; clip: true; spacing: 2; topMargin: DS.space.s
            boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: list }
            delegate: MacroButton {
                id: line
                width: list.width - DS.space.s; height: DS.height.row
                contentItem: RowLayout {
                    spacing: DS.space.m
                    Symbol { Layout.leftMargin: DS.space.m + 2; name: line.symbol; size: 16; color: line.color }
                    Text { Layout.fillWidth: true; Layout.leftMargin: 2; text: line.name; font: DS.body; color: line.lit ? DS.ink : DS.ink2; elide: Text.ElideRight }
                    Text { Layout.rightMargin: DS.space.m; visible: text !== ""; text: line.shortcut; font: DS.caption; color: DS.ink3 }
                }
                background: Rectangle { radius: DS.radius.s; color: line.lit ? DS.selected : line.hovered ? DS.hover : "transparent"; border.color: DS.line3; border.width: line.visualFocus ? 1 : 0 }
            }
            footer: Item { width: list.width; height: 24; Reorder { kind: "macro"; movable: false; onDropped: k => Tools.move("macros", k, "") } }
        }
    }
    DSMenu {
        id: menu
        property string key
        DSMenuItem { text: "Edit…"; symbol: "pencil"; onTriggered: Tools.edit("macros", menu.key) }
        DSMenuItem { text: "Duplicate"; symbol: "plus.square.on.square"; onTriggered: Tools.duplicate("macros", menu.key) }
        DSMenuSeparator {}
        DSMenuItem { text: "Delete…"; symbol: "trash"; danger: true; onTriggered: asking.remove("macros", menu.key) }
    }
    Questions { id: asking }
}
