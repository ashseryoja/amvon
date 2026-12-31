import QtQuick
import QtCore
import Amvon.Core
import Amvon.Design

AppWindow {
    id: root
    title: "Amvon"
    bar: 48
    width: 1440; height: 860
    minimumWidth: shell.smallestWidth; minimumHeight: shell.smallestHeight
    /// The place it had as an ordinary window, and whether it filled the screen when it was closed.
    Settings { id: kept; category: "MainWindow"; property bool isKnown: false; property bool maximized: false; property real x: 0; property real y: 0; property real width: 1440; property real height: 860 }
    property bool startsMaximized: false
    Component.onCompleted: { if (kept.isKnown) { x = kept.x; y = kept.y; width = kept.width; height = kept.height; startsMaximized = kept.maximized } }
    function keep() {
        if (visibility === Window.Windowed) { kept.x = x; kept.y = y; kept.width = width; kept.height = height; kept.maximized = false; kept.isKnown = true }
        else if (visibility === Window.Maximized) kept.maximized = true
    }
    Timer { id: later; interval: 500; onTriggered: root.keep() }
    onXChanged: later.restart()
    onYChanged: later.restart()
    onWidthChanged: later.restart()
    onHeightChanged: later.restart()
    onVisibilityChanged: later.restart()
    onClosing: keep()
    function openMenu() { shell.openMenu() }
    /// Whether to quit: see `Leaving`.
    signal answered(bool quits)
    function ask(question, detail, action) { leaving.ask(question, detail, action, () => root.answered(true)) }
    Ask { id: leaving; onClosed: root.answered(false) }
    Shell { id: shell; anchors.fill: parent; buttonsLeft: root.buttonsLeft; buttonsRight: root.buttonsRight }
}
