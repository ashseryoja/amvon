import QtQuick
import QtQuick.Controls.Basic
import Amvon.Core
import Amvon.Design

/// The small window over the icon beside the clock. It closes with Esc and with a click anywhere else.
ApplicationWindow {
    id: root
    /// How high it would like to be. The one who places it knows how much room there is.
    readonly property real tall: column.implicitHeight + 2
    /// Keys here belong to what has the focus, not to the slides.
    readonly property bool keepsKeys: true
    width: 344; height: tall
    title: "Amvon"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: DS.bg
    font: DS.body
    background: Ground {}
    Shortcut { sequences: ["Esc"]; onActivated: root.hide() }
    Flickable {
        id: page
        anchors { fill: parent; margins: 1 }
        contentWidth: width; contentHeight: column.implicitHeight; interactive: false; clip: true
        ScrollBar.vertical: SlimScrollBar { policy: page.contentHeight > page.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        WheelScroll { flickable: page }
        Column {
            id: column
            width: page.width
            Item {
                width: parent.width; height: 40
                Text { x: DS.space.l; anchors.verticalCenter: parent.verticalCenter; text: "Amvon"; font: DS.display(13); color: DS.ink }
                IconButton { anchors { right: parent.right; rightMargin: DS.space.m; verticalCenter: parent.verticalCenter } size: 28; symbol: "macwindow"; label: "Open Amvon"; onClicked: { root.hide(); App.ui.openWindow("main") } }
            }
            Repeater {
                model: App.ui.entries("tray")
                Column { required property var modelData; width: column.width; Hairline { width: parent.width } Loader { width: parent.width; source: parent.modelData.view } }
            }
        }
    }
    Rectangle { anchors.fill: parent; color: "transparent"; border.color: DS.line2 }
}
