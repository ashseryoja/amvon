import QtQuick

/// A floating panel: the only container with its own background. Children fill it and are clipped to its corners by `clip` only at the edges: leave a little room.
Item {
    id: root
    default property alias content: inner.data
    property real radius: DS.radius.l
    property bool shadowed: false
    Rectangle { anchors.fill: parent; radius: root.radius; color: DS.panel }
    Rectangle {
        anchors.fill: parent; radius: root.radius
        gradient: Gradient { GradientStop { position: 0; color: DS.white(0.045) } GradientStop { position: 0.5; color: DS.white(0.008) } GradientStop { position: 1; color: "transparent" } }
    }
    Item { id: inner; anchors.fill: parent; anchors.margins: 1; clip: true }
    // Edge of glass: lit from above.
    Edge { anchors.fill: parent; radius: root.radius }
}
