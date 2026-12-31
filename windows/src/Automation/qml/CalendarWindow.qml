import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Automation

/// Slides, macros and timers that start at a set time.
Item {
    id: root
    readonly property real smallestWidth: 780
    readonly property real smallestHeight: 470
    CalendarPage { id: page }
    WindowUndo { undo: page.undo }
    WindowKeys { keys: ["Ctrl+N"]; onPressed: root.add() }
    /// Whoever types gives up the field first, so what was typed goes where it belongs.
    function settle() { list.forceActiveFocus() }
    function add() { settle(); page.add(); list.show() }
    Component.onCompleted: settle()
    EmptyState {
        anchors.fill: parent; visible: list.count === 0
        symbol: "calendar.badge.clock"; title: "Nothing is scheduled"; hint: "Start a slide, macro or timer at a set time."
        DSButton { text: "Add event"; kind: "primary"; key: Fonts.main + "N"; tip: "Add event"; onClicked: root.add() }
    }
    RowLayout {
        visible: list.count > 0
        anchors.fill: parent; spacing: 0
        ColumnLayout {
            Layout.preferredWidth: 340; Layout.maximumWidth: 340; Layout.minimumWidth: 270; Layout.fillHeight: true; spacing: 0
            ListView {
                id: list
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.m
                model: page.events; clip: true; spacing: 2; topMargin: DS.space.m; bottomMargin: 0
                boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                activeFocusOnTab: true
                currentIndex: -1 // or the first row would take the keys
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: list }
                function show() { positionViewAtIndex(page.events.indexOf(page.selected), ListView.Contain) }
                function step(by) { page.step(by); show() }
                footer: Item { width: list.width; height: 24; Reorder { kind: "event"; movable: false; onDropped: id => page.move(id, "") } }
                Keys.onUpPressed: step(-1)
                Keys.onDownPressed: step(1)
                Keys.onDeletePressed: page.remove(page.selected)
                Keys.onPressed: e => { if (Qt.platform.os === "osx" && e.key === Qt.Key_Backspace) { page.remove(page.selected); e.accepted = true } }
                delegate: Item {
                    id: row
                    required property int index
                    required property string key
                    required property string name
                    required property string when
                    required property bool isOn
                    required property bool needsAction
                    required property bool isPast
                    width: list.width - DS.space.m; height: 48
                    Reorder { kind: "event"; key: row.key; rows: page.events; onDropped: (id, before) => page.move(id, before) }
                    TapHandler { acceptedButtons: Qt.RightButton; onTapped: { menu.key = row.key; menu.index = row.index; menu.popup() } }
                    ListRow {
                        id: face
                        anchors.fill: parent
                        selected: row.key === page.selected
                        Accessible.name: row.name; Accessible.description: row.when; Accessible.selected: selected
                        onClicked: { root.settle(); page.selected = row.key }
                        ColumnLayout {
                            spacing: 2; opacity: row.isOn ? 1 : 0.5
                            Text { id: words; Layout.fillWidth: true; text: row.name; font: DS.body; color: face.inkColor; elide: Text.ElideRight }
                            Text { id: time; Layout.fillWidth: true; text: row.when; font: DS.caption; color: DS.ink3; elide: Text.ElideRight }
                        }
                        Symbol { id: warning; visible: row.needsAction; name: "exclamationmark.triangle"; size: 16; color: DS.warn; Accessible.role: Accessible.StaticText; Accessible.name: "No action chosen"; HoverHandler { id: over } Tip { text: "Choose an action for this event"; shown: over.hovered && warning.visible } }
                        Text { visible: row.isPast; text: "Past"; font: DS.caption; color: DS.ink3 }
                        Toggle { checked: row.isOn; Accessible.name: row.name + " is on"; onToggled: page.setOn(row.key, checked) }
                        Tip { text: row.name + "\n" + row.when; shown: face.hovered && !over.hovered && (words.truncated || time.truncated) }
                    }
                }
            }
            Hairline { Layout.fillWidth: true }
            RowLayout {
                Layout.margins: DS.space.m; spacing: DS.space.xs
                IconButton { symbol: "plus"; label: "Add event"; key: Fonts.main + "N"; onClicked: root.add() }
                IconButton { symbol: "trash"; label: "Delete"; enabled: page.selected !== ""; onClicked: page.remove(page.selected) }
                Item { Layout.fillWidth: true }
                Choice { look: "pill"; label: "What to do with events missed while this computer slept or Amvon was closed"; items: page.limits; value: page.limit; text: shown || "Run up to " + Math.round(page.limit / 60) + " minutes late"; onPicked: v => page.limit = v }
            }
        }
        Hairline { vertical: true; Layout.fillHeight: true }
        ColumnLayout {
            spacing: 0
            ScrollColumn {
                Layout.fillWidth: true; Layout.fillHeight: true; spacing: DS.space.m
                Field { title: "Name"; NameBox { Layout.preferredWidth: 340; name: page.name; allowsEmpty: true; placeholderText: page.plainName || "Optional"; onRenamed: t => page.name = t } }
                Field { title: "Action"; ActionField { Layout.preferredWidth: 340; command: page.command; onPicked: c => page.command = c } }
                Field { title: "Repeat"; Segments { items: [{ value: false, title: "Once" }, { value: true, title: "By day of the week" }]; value: page.isWeekly; onPicked: v => page.isWeekly = v } }
                Field {
                    visible: page.isWeekly; title: "Days"
                    Row {
                        spacing: DS.space.xs
                        Repeater {
                            model: page.days
                            AbstractButton {
                                id: day
                                required property var modelData
                                width: 42; height: 28
                                focusPolicy: Qt.TabFocus
                                Accessible.role: Accessible.CheckBox; Accessible.name: modelData.name; Accessible.checked: modelData.on
                                onClicked: page.toggleDay(modelData.day)
                                contentItem: Text { text: day.modelData.title; font: DS.small; color: day.modelData.on ? "#000000" : DS.ink2; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                background: Rectangle { radius: height / 2; color: day.modelData.on ? "#ffffff" : day.hovered ? DS.pressed : DS.raised; border.color: DS.line3; border.width: day.visualFocus ? 1 : 0 }
                            }
                        }
                    }
                }
                Field { title: page.isWeekly ? "Time" : "Date and time"; MomentField { owner: page } }
                DSButton { Layout.alignment: Qt.AlignRight; text: "Run now"; kind: "outline"; enabled: page.plainName !== ""; tip: "Runs this action once, right now, on air"; onClicked: page.runNow() }
            }
            Hairline { Layout.fillWidth: true }
            RowLayout {
                Layout.preferredHeight: 210; Layout.maximumHeight: 210; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl
                spacing: DS.space.xxl
                Runs { title: "Next"; empty: "Nothing is coming up"; runs: page.coming; timeWidth: 132 }
                Runs { Layout.fillWidth: false; Layout.preferredWidth: 200; title: "Done"; empty: "Nothing yet"; runs: page.done; timeWidth: 52 }
            }
        }
    }
    component Runs: ColumnLayout {
        id: runsRoot
        property string title
        property string empty
        property var runs: []
        property real timeWidth
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; Layout.topMargin: DS.space.xl
        spacing: DS.space.s
        SectionLabel { text: runsRoot.title }
        Text { visible: runsRoot.runs.length === 0; text: runsRoot.empty; font: DS.small; color: DS.ink3 }
        Repeater {
            model: runsRoot.runs
            RowLayout {
                id: run
                required property var modelData
                spacing: DS.space.m
                Text { Layout.preferredWidth: runsRoot.timeWidth; text: run.modelData.time; font: DS.small; color: DS.ink3 }
                Text { Layout.fillWidth: true; text: run.modelData.text; font: DS.small; color: run.modelData.isProblem ? DS.bad : DS.ink2; elide: Text.ElideRight; HoverHandler { id: over } Tip { text: run.modelData.text; shown: over.hovered && parent.truncated } }
            }
        }
    }
    DSMenu {
        id: menu
        property string key
        property int index
        DSMenuItem { text: "Move up"; symbol: "arrow.up"; enabled: menu.index > 0; onTriggered: page.shift(menu.key, -1) }
        DSMenuItem { text: "Move down"; symbol: "arrow.down"; enabled: menu.index < list.count - 1; onTriggered: page.shift(menu.key, 1) }
        DSMenuSeparator {}
        DSMenuItem { text: "Duplicate"; symbol: "plus.square.on.square"; onTriggered: page.duplicate(menu.key) }
        DSMenuItem { text: "Delete"; symbol: "trash"; danger: true; onTriggered: page.remove(menu.key) }
    }
}
