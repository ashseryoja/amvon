import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// A choice from a long list, found by typing part of its name: fonts, presentations, slides.
/// `find(words)` gives [{value, title, detail}]; it is asked only while the list is open.
AbstractButton {
    id: root
    property string label
    property string shown
    property var value
    property string prompt: "Search"
    property string nothing: "Nothing found"
    property var find: words => []
    signal picked(var value)
    implicitHeight: DS.height.control
    implicitWidth: 150
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ComboBox
    Accessible.name: label; Accessible.description: shown
    onClicked: { list.active = true; list.item.start() }
    contentItem: Item {
        Text { anchors { left: parent.left; leftMargin: DS.space.m; right: arrow.left; rightMargin: 4; verticalCenter: parent.verticalCenter } text: root.shown || "Choose…"; font: DS.body; color: root.shown ? DS.ink : DS.ink4; elide: Text.ElideMiddle }
        Symbol { id: arrow; anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } name: "chevron.up.chevron.down"; size: 13; color: DS.ink3 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.hovered ? DS.hover : DS.well; border.color: root.visualFocus ? DS.line3 : DS.line }
    Tip { text: root.label; shown: root.hovered && !root.down }
    Loader {
        id: list
        active: false
        sourceComponent: Popover {
            id: pop
            property var hits: []
            function start() { field.text = ""; search(); view.currentIndex = hits.findIndex(h => h.value === root.value); open(); field.forceActiveFocus(); if (view.currentIndex >= 0) view.positionViewAtIndex(view.currentIndex, ListView.Center) }
            function search() { hits = root.find(field.text); view.currentIndex = field.text !== "" && hits.length ? 0 : -1 }
            function pick(i) { if (i < 0 || i >= hits.length) return; const v = hits[i].value; close(); root.picked(v) }
            anchor: root
            padding: DS.space.l
            contentItem: ColumnLayout {
                spacing: DS.space.m
                TextBox {
                    id: field
                    Layout.preferredWidth: 316
                    symbol: "magnifyingglass"; placeholderText: root.prompt
                    onTextEdited: pop.search()
                    onAccepted: pop.pick(view.currentIndex)
                    Keys.onDownPressed: view.incrementCurrentIndex()
                    Keys.onUpPressed: view.decrementCurrentIndex()
                }
                ListView {
                    id: view
                    Layout.fillWidth: true; Layout.preferredHeight: 300
                    model: pop.hits; clip: true; spacing: 2; reuseItems: true
                    boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                    highlightMoveDuration: 0
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: view }
                    delegate: ListRow {
                        id: line
                        required property var modelData
                        required property int index
                        width: view.width
                        selected: ListView.isCurrentItem || modelData.value === root.value
                        onClicked: pop.pick(index)
                        Text { Layout.fillWidth: true; text: line.modelData.title; font: DS.body; color: line.inkColor; elide: Text.ElideRight }
                        Text { visible: text !== ""; text: line.modelData.detail || ""; font: DS.caption; color: DS.ink3 }
                    }
                    Text { anchors.centerIn: parent; visible: view.count === 0; text: root.nothing; font: DS.small; color: DS.ink3 }
                }
            }
        }
    }
}
