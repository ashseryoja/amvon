import QtQuick
import Amvon.Design

/// A search field in the form of a capsule.
TextBox {
    id: root
    implicitHeight: 28; implicitWidth: 150
    leftPadding: 27; rightPadding: 24
    font: DS.small
    placeholderText: "Search"
    Keys.onEscapePressed: e => { if (text === "") { e.accepted = false; return } clear(); textEdited() }
    background: Rectangle { radius: height / 2; color: DS.well; border.color: root.activeFocus ? DS.line3 : DS.line; Symbol { x: 9; anchors.verticalCenter: parent.verticalCenter; name: "magnifyingglass"; size: 12; color: DS.ink3 } }
    IconButton { visible: root.text !== ""; anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter } size: 22; symbol: "xmark.circle.fill"; label: "Clear search"; onClicked: { root.clear(); root.textEdited(); root.forceActiveFocus() } }
}
