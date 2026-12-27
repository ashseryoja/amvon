import QtQuick
/// A card inside a panel, for example a slide or a timer: things the user picks.
Item {
    id: root
    property bool selected: false
    property bool live: false
    property real radius: DS.radius.m
    default property alias content: inner.data
    Rectangle { anchors.fill: parent; radius: root.radius; color: DS.card }
    Item { id: inner; anchors.fill: parent }
    Rectangle { anchors.fill: parent; radius: root.radius; color: "transparent"; border.color: root.live ? DS.live : root.selected ? "#ffffff" : DS.line; border.width: root.live || root.selected ? 2 : 1 }
}
