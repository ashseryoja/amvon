import QtQuick
import QtCore
import Amvon.Core
import Amvon.Design

/// Opens a window where and as large as it was left, also when it filled the screen. `Windows` brings it back if its monitor is gone.
Item {
    id: root
    /// What this is remembered under.
    required property string name
    required property AppWindow window
    visible: false
    Settings { id: kept; category: root.name; property bool isKnown: false; property bool maximized: false; property real x: 0; property real y: 0; property real width: 0; property real height: 0 }
    Component.onCompleted: { if (kept.isKnown) { window.x = kept.x; window.y = kept.y; window.width = kept.width; window.height = kept.height; window.startsMaximized = kept.maximized } }
    /// The place it has as an ordinary window stays known while it fills the screen.
    function keep() {
        if (window.visibility === Window.Windowed) { kept.x = window.x; kept.y = window.y; kept.width = window.width; kept.height = window.height; kept.maximized = false; kept.isKnown = true }
        else if (window.visibility === Window.Maximized) kept.maximized = true
    }
    Timer { id: later; interval: 500; onTriggered: root.keep() }
    Connections {
        target: root.window
        function onXChanged() { later.restart() }
        function onYChanged() { later.restart() }
        function onWidthChanged() { later.restart() }
        function onHeightChanged() { later.restart() }
        function onVisibilityChanged() { later.restart() }
        function onClosing() { root.keep() }
    }
}
