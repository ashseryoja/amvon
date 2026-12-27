import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// A font family, found by typing a part of its name. `onPicked: f => …`
AbstractButton {
    id: root
    property string family
    property var families: []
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
        onOpened: { find.text = ""; list.currentIndex = root.families.indexOf(root.family); list.positionViewAtIndex(Math.max(0, list.currentIndex), ListView.Center); find.forceActiveFocus() }
        function take(f) { if (f) root.picked(f); close() }
        contentItem: ColumnLayout {
            spacing: DS.space.s
            TextBox {
                id: find
                Layout.fillWidth: true; symbol: "magnifyingglass"; placeholderText: "Search fonts"; Accessible.name: placeholderText
                onTextEdited: list.currentIndex = list.count > 0 ? 0 : -1
                onAccepted: pop.take(list.model[list.currentIndex])
                Keys.onDownPressed: list.incrementCurrentIndex()
                Keys.onUpPressed: list.decrementCurrentIndex()
            }
            ListView {
                id: list
                implicitWidth: 240; implicitHeight: 280
                clip: true; boundsBehavior: Flickable.StopAtBounds; reuseItems: true
                model: { const t = find.text.trim().toLowerCase(); return t === "" ? root.families : root.families.filter(f => f.toLowerCase().includes(t)) }
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: list }
                delegate: ListRow {
                    required property string modelData
                    required property int index
                    width: ListView.view.width; text: modelData; selected: ListView.isCurrentItem
                    Accessible.role: Accessible.ListItem; Accessible.name: modelData
                    onClicked: pop.take(modelData)
                    Symbol { visible: parent.parent.modelData === root.family; name: "checkmark"; size: 13; color: DS.ink3 }
                }
                Text { visible: list.count === 0; anchors.centerIn: parent; text: "No font has this in its name"; font: DS.small; color: DS.ink3 }
            }
        }
    }
}
