import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// At the end of a row: a megaphone for announcements, and in red what is on the screen.
Row {
    id: root
    property bool live: false
    property bool announced: false
    property bool announces: false
    spacing: DS.space.s
    visible: live || announced || announces
    Symbol {
        id: horn
        visible: root.announced || root.announces; anchors.verticalCenter: parent.verticalCenter
        name: root.announced ? "megaphone.fill" : "megaphone"; size: 13; color: root.announced ? DS.live : DS.ink3
        HoverHandler { id: onHorn }
        Tip { text: root.announced ? "On air as an announcement" : "Announcement: plays over the main slides"; shown: onHorn.hovered }
    }
    Rectangle { visible: root.live; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: 3.5; color: DS.live; HoverHandler { id: onDot } Tip { text: "On air"; shown: onDot.hovered } }
}
