import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// The frame all our windows share: black to its edges, with the system's own buttons lying on it.
ApplicationWindow {
    id: root
    /// Room at the top for the title and the window's buttons.
    property real bar: 40
    /// Room the system's window buttons need.
    readonly property real buttonsLeft: Qt.platform.os === "osx" ? 76 : 0
    readonly property real buttonsRight: Qt.platform.os === "windows" ? 138 : 0
    /// Set by `WindowPlace` before the window is seen.
    property bool startsMaximized: false
    signal systemMenuWanted()
    default property alias content: page.data
    flags: Qt.platform.os === "windows" ? Qt.Window : Qt.Window | Qt.ExpandedClientAreaHint | Qt.NoTitleBarBackgroundHint
    color: DS.bg
    font: DS.body
    topPadding: 0; leftPadding: 0; rightPadding: 0; bottomPadding: 0
    background: Ground {}
    Item {
        width: root.width; height: root.bar
        DragHandler { target: null; grabPermissions: PointerHandler.CanTakeOverFromAnything; onActiveChanged: if (active) root.startSystemMove() }
        TapHandler { onDoubleTapped: root.visibility === Window.Maximized ? root.showNormal() : root.showMaximized() }
        TapHandler { acceptedButtons: Qt.RightButton; onTapped: root.systemMenuWanted() }
    }
    Item { id: page; anchors.fill: parent }
    WindowButtons { window: root; visible: Qt.platform.os === "windows"; height: root.bar; anchors { top: parent.top; right: parent.right } }
}
