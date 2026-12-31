import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.LiveTools

Item {
    id: root
    Loader { anchors.fill: parent; active: Tools.isEditingLook; sourceComponent: TimerLook {} }
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        visible: !Tools.isEditingLook
        PanelHeader {
            title: "Timers"
            IconButton { visible: Tools.timerCount > 1; symbol: "play"; label: "Start all timers"; key: Fonts.main + "T"; enabled: !Tools.allRunning; onClicked: Tools.startAll() }
            IconButton { visible: Tools.timerCount > 1; symbol: "pause"; label: "Stop all timers"; enabled: Tools.anyRunning; onClicked: Tools.stopAll() }
            IconButton { visible: Tools.timerCount > 1; symbol: "arrow.counterclockwise"; label: "Reset all timers"; enabled: Tools.anyMoved; onClicked: Tools.resetAll() }
            IconButton { symbol: "textformat"; label: "How timers look on the screen"; onClicked: Tools.isEditingLook = true }
            IconButton { id: plus; symbol: "plus"; label: "Add timer"; onClicked: adding.start(plus) }
        }
        EmptyState {
            visible: Tools.timerCount === 0; Layout.fillWidth: true; Layout.fillHeight: true
            symbol: "timer"; title: "No timers yet"; hint: "Add one, then click it to show it on the screen."
            DSButton { id: first; text: "Add timer"; kind: "primary"; onClicked: adding.start(first) }
        }
        ListView {
            id: list
            visible: Tools.timerCount > 0; Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.m
            model: Tools.timers; clip: true; spacing: DS.space.m
            topMargin: DS.space.m; bottomMargin: DS.space.m
            boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: list }
            delegate: TimerCard {
                id: card
                width: list.width - DS.space.m
                opacity: order.dragging ? 0.5 : 1
                onEdited: button => changing.start(button, key)
                onMenuAsked: menu.show(card)
                Reorder { id: order; kind: "timer"; key: card.key; rows: Tools.timers; onDropped: (k, before) => Tools.move("timers", k, before) }
            }
            footer: Item { width: list.width; height: 24; Reorder { kind: "timer"; movable: false; onDropped: k => Tools.move("timers", k, "") } }
        }
    }
    DSMenu {
        id: menu
        property string key
        property bool shown
        function show(card) { key = card.key; shown = card.shown; popup() }
        DSMenuItem { text: menu.shown ? "Hide from the screen" : "Show on the screen"; symbol: menu.shown ? "eye.slash" : "eye"; onTriggered: Tools.showTimer(menu.key, !menu.shown) }
        DSMenuSeparator {}
        DSMenuItem { text: "Edit…"; symbol: "pencil"; onTriggered: Tools.edit("timers", menu.key) }
        DSMenuItem { text: "Duplicate"; symbol: "plus.square.on.square"; onTriggered: Tools.duplicate("timers", menu.key) }
        DSMenuSeparator {}
        DSMenuItem { text: "Delete…"; symbol: "trash"; danger: true; onTriggered: asking.remove("timers", menu.key) }
    }
    // One of each for all cards.
    Popover {
        id: changing
        function start(button, key) { edited.timer = key; anchor = button; open(); fields.begin() }
        TimerEdit { id: edited }
        contentItem: TimerFields { id: fields; edit: edited; implicitWidth: 352 }
    }
    Popover {
        id: adding
        function start(button) { made.renew(); anchor = button; open(); newFields.begin() }
        function add() { made.add(); close() }
        TimerEdit { id: made }
        contentItem: ColumnLayout {
            spacing: DS.space.m
            Keys.onReturnPressed: adding.add()
            Keys.onEnterPressed: adding.add()
            Text { text: "New timer"; font: DS.title; color: DS.ink; Layout.bottomMargin: DS.space.xs }
            TimerFields { id: newFields; edit: made; atOnce: true; Layout.preferredWidth: 352 }
            RowLayout {
                Layout.topMargin: DS.space.s; Layout.alignment: Qt.AlignRight; spacing: DS.space.m
                DSButton { text: "Cancel"; onClicked: adding.close() }
                DSButton { text: "Add"; kind: "primary"; onClicked: adding.add() }
            }
        }
    }
    Questions { id: asking }
}
