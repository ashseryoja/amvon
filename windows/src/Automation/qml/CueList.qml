import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Automation

/// The cues of a timeline as a list. A click chooses a cue; a double click, Return or the arrow beside it opens what it does.
ColumnLayout {
    id: root
    required property TimelinePage owner
    function take() { list.forceActiveFocus() }
    /// The list of actions, under the arrow of this cue.
    function change(key) { owner.pick(key, false, false); const i = owner.cues.indexOf(key); list.positionViewAtIndex(i, ListView.Contain); const row = list.itemAtIndex(i); if (row) picker.show(row.arrow, key) }
    spacing: 0
    Connections { target: root.owner; function onSelectionChanged() { if (root.owner.shown) list.positionViewAtIndex(root.owner.cues.indexOf(root.owner.shown), ListView.Contain) } }
    ListView {
        id: list
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.m
        model: root.owner.cues; clip: true; spacing: 2; topMargin: DS.space.m; bottomMargin: DS.space.m
        boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
        activeFocusOnTab: true
        currentIndex: -1 // or the first row would take the keys
        ScrollBar.vertical: SlimScrollBar {}
        WheelScroll { flickable: list }
        Keys.onUpPressed: e => root.owner.step(-1, e.modifiers & Qt.ShiftModifier)
        Keys.onDownPressed: e => root.owner.step(1, e.modifiers & Qt.ShiftModifier)
        Keys.onDeletePressed: root.owner.remove()
        Keys.onReturnPressed: if (root.owner.shown) root.change(root.owner.shown)
        Keys.onEnterPressed: if (root.owner.shown) root.change(root.owner.shown)
        Keys.onEscapePressed: root.owner.pickNothing()
        Keys.onPressed: e => {
            if (e.matches(StandardKey.SelectAll)) { root.owner.pickAll(); e.accepted = true }
            else if (Qt.platform.os === "osx" && e.key === Qt.Key_Backspace) { root.owner.remove(); e.accepted = true }
        }
        delegate: ListRow {
            id: row
            required property string key
            required property string timeText
            required property real time
            required property string title
            required property string symbol
            required property bool isChosen
            readonly property alias arrow: arrow
            property int held: 0
            width: list.width - DS.space.m
            selected: isChosen
            Accessible.name: timeText + ", " + title; Accessible.selected: isChosen
            onClicked: { root.owner.pick(key, held & Qt.ControlModifier, held & Qt.ShiftModifier); held = 0; root.take() }
            onDoubleClicked: root.change(key)
            // The Enter that ends typing goes no further, or it would open the list of actions.
            Keys.onReturnPressed: if (arrow.activeFocus) root.change(key)
            Keys.onEnterPressed: if (arrow.activeFocus) root.change(key)
            ValueBox {
                Layout.preferredWidth: 84; label: "Time"; tip: "Time: 75.5, 1:15.5 or 1:02:03"
                background: null; leftPadding: 0; horizontalAlignment: TextInput.AlignLeft
                value: row.time; write: v => root.owner.time(v); read: s => root.owner.read(s); step: (v, by) => Math.max(0, v + by * 0.1)
                onTaken: v => root.owner.setTime(row.key, v)
            }
            Symbol { Layout.preferredWidth: 18; name: row.symbol; size: 14; color: DS.ink3 }
            Text { id: words; Layout.fillWidth: true; text: row.title; font: DS.body; color: row.inkColor; elide: Text.ElideMiddle }
            IconButton { id: arrow; symbol: "chevron.down"; label: "Choose another action"; key: "Enter"; size: 26; onClicked: root.change(row.key) }
            Tip { text: row.title; shown: row.hovered && words.truncated && !arrow.hovered }
            PointHandler { parent: row; onActiveChanged: if (active) row.held = point.modifiers }
            TapHandler { parent: row; acceptedButtons: Qt.RightButton; onTapped: menu.at(row.key, row.isChosen) }
        }
        EmptyState { anchors.fill: parent; visible: list.count === 0; symbol: "record.circle"; title: "No cues yet"; hint: "Press Record, then Play, and run the show." }
    }
    Hairline { Layout.fillWidth: true }
    RowLayout {
        Layout.margins: DS.space.m; spacing: DS.space.xs
        DSButton {
            id: adding
            /// While the list of actions is open, the time at which it was opened: the timeline may play on.
            property real at: -1
            text: "Add cue at " + (at < 0 ? root.owner.positionText : root.owner.time(at)); symbol: "plus"
            onClicked: { at = root.owner.position; picker.show(adding, "") }
        }
        IconButton { symbol: "trash"; label: "Delete"; enabled: root.owner.hasSelection; onClicked: root.owner.remove() }
        Item { Layout.fillWidth: true }
        Text { Layout.rightMargin: DS.space.m; text: root.owner.countText; font: DS.small; color: DS.ink3 }
    }
    CueMenu { id: menu; owner: root.owner; changes: true; onChanging: key => root.change(key) }
    Loader {
        id: picker
        /// The cue that gets another action, or none for a new one.
        property string key
        property Item button
        function show(under, cue) { button = under; key = cue; active = true; item.open() }
        active: false
        sourceComponent: ActionPicker {
            anchor: picker.button; above: picker.key === ""
            onPicked: c => { if (picker.key) root.owner.setCommand(picker.key, c); else root.owner.add(c, adding.at); close() }
            onClosed: { adding.at = -1; picker.active = false; root.take() }
        }
    }
}
