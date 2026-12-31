import QtQuick

/// A field to search with. `onTextEdited: model.words = text`. Esc or the cross empty it, a second Esc goes on to whoever waits for it. `capsule`: for bars.
TextBox {
    id: root
    property bool capsule: false
    function empty() { clear(); textEdited() }
    symbol: "magnifyingglass"
    implicitHeight: capsule ? 28 : DS.height.control
    leftPadding: capsule ? 27 : 30; rightPadding: text === "" ? DS.space.m : 26
    font: capsule ? DS.small : DS.body
    placeholderText: "Search"
    Accessible.name: placeholderText
    Accessible.role: Accessible.EditableText
    radius: capsule ? height / 2 : DS.radius.s
    Keys.onEscapePressed: e => { if (text === "") e.accepted = false; else empty() }
    IconButton { visible: root.text !== ""; anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter } size: 22; tint: DS.ink3; symbol: "xmark.circle.fill"; label: "Clear search"; focusPolicy: Qt.NoFocus; onClicked: root.empty() }
}
