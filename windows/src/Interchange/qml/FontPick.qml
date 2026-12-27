import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// A font family, found by typing a part of its name. Those that can draw the letters of the text come first.
AbstractButton {
    id: root
    property string family
    property var fitting: []
    property var others: []
    signal picked(string family)
    implicitHeight: DS.height.control
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ComboBox; Accessible.name: "Font: " + family
    onClicked: pop.open()
    Keys.onDownPressed: pop.open()
    contentItem: Item {
        Text { anchors { left: parent.left; leftMargin: DS.space.m; right: arrow.left; rightMargin: DS.space.s; verticalCenter: parent.verticalCenter } text: root.family; font: DS.body; color: DS.ink; elide: Text.ElideMiddle }
        Symbol { id: arrow; anchors { right: parent.right; rightMargin: DS.space.s; verticalCenter: parent.verticalCenter } name: "chevron.up.chevron.down"; size: 13; color: DS.ink3 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.hovered ? DS.hover : DS.well; border.color: root.visualFocus || pop.visible ? DS.line3 : DS.line }
    Tip { text: "Font"; shown: root.hovered && !pop.visible }
    Popover {
        id: pop
        padding: DS.space.m
        readonly property var rows: {
            const t = find.text.trim().toLowerCase(), take = l => t === "" ? l : l.filter(f => f.toLowerCase().includes(t)), a = take(root.fitting), b = take(root.others)
            return a.map(f => ({ name: f, rest: false })).concat(b.map((f, i) => ({ name: f, rest: root.fitting.length > 0 })))
        }
        onOpened: { find.text = ""; list.currentIndex = rows.findIndex(r => r.name === root.family); list.positionViewAtIndex(Math.max(0, list.currentIndex), ListView.Center); find.forceActiveFocus() }
        function take(r) { if (r) root.picked(r.name); close() }
        contentItem: ColumnLayout {
            spacing: DS.space.s
            TextBox {
                id: find
                Layout.fillWidth: true; symbol: "magnifyingglass"; placeholderText: "Search fonts"; Accessible.name: placeholderText
                onTextEdited: list.currentIndex = list.count > 0 ? 0 : -1
                onAccepted: pop.take(pop.rows[list.currentIndex])
                Keys.onDownPressed: list.incrementCurrentIndex()
                Keys.onUpPressed: list.decrementCurrentIndex()
            }
            ListView {
                id: list
                implicitWidth: 260; implicitHeight: 300
                clip: true; boundsBehavior: Flickable.StopAtBounds; reuseItems: true
                model: pop.rows
                section.property: "modelData.rest"
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: list }
                delegate: Column {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool first: modelData.rest && (index === 0 || !pop.rows[index - 1].rest)
                    width: ListView.view.width
                    Text { visible: row.first; height: 28; verticalAlignment: Text.AlignVCenter; leftPadding: DS.space.m; text: "Fonts without these letters"; font: DS.caption; color: DS.ink3 }
                    ListRow { width: parent.width; text: row.modelData.name; selected: row.ListView.isCurrentItem; Accessible.role: Accessible.ListItem; Accessible.name: text; onClicked: pop.take(row.modelData); Symbol { visible: row.modelData.name === root.family; name: "checkmark"; size: 13; color: DS.ink3 } }
                }
                Text { visible: list.count === 0; anchors.centerIn: parent; text: "No font has this in its name"; font: DS.small; color: DS.ink3 }
            }
        }
    }
}
