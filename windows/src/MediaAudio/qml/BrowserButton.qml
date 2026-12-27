import QtQuick
import Amvon.Core
import Amvon.Design
import Amvon.MediaAudio

/// The button in the middle of the top bar. Pressed again, it goes back to the slides.
IconButton {
    readonly property bool isOpen: App.ui.mode === "browser"
    readonly property bool isLive: Media.browser.air === "on"
    symbol: "globe"; label: isOpen ? "Back to the slides" : "Browser"; active: isOpen; size: 34
    Accessible.description: isLive ? "On screen" : ""
    onClicked: App.ui.mode = isOpen ? "show" : "browser"
    Rectangle { visible: parent.isLive; anchors { top: parent.top; right: parent.right } width: 9; height: 9; radius: 4.5; color: DS.live; border { width: 1.5; color: "#000000" } }
}
