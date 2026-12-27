import QtQuick
import Amvon.Core
import Amvon.Design
import Amvon.MediaAudio

/// Takes an address, or words to search for.
TextBox {
    id: root
    readonly property Browser page: Media.browser
    readonly property var searches: ({ youtube: "YouTube", google: "Google" })
    leftPadding: engine.width + 24; rightPadding: DS.space.l
    font: DS.small
    placeholderText: "Search or enter an address"
    Accessible.name: "Address"
    background: Rectangle { radius: height / 2; color: DS.raised; border.color: root.activeFocus ? DS.line3 : DS.line }
    function rest() { text = page.shortAddress; cursorPosition = 0 }
    onAccepted: { if (page.go(text)) { focus = false; page.enter() } else isWrong = true }
    onTextEdited: isWrong = false
    onActiveFocusChanged: {
        isWrong = false
        if (activeFocus) { if (page.isOpen && page.address !== "") text = page.address; selectAll() } else if (text === "" || page.isOpen) rest()
    }
    Keys.onEscapePressed: { focus = false; rest() }
    Component.onCompleted: { rest(); if (!page.isOpen) forceActiveFocus() }
    Connections {
        target: root.page
        function onAddressChanged() { if (!root.activeFocus || root.text === "") root.rest() }
        // Whoever opened a page wants to look at it.
        function onIsOpenChanged() { if (root.page.isOpen) root.focus = false; else root.text = "" }
        function onAddressWanted() { root.forceActiveFocus(Qt.ShortcutFocusReason); root.selectAll() }
    }
    TitleMenu {
        id: engine
        x: DS.space.m; anchors.verticalCenter: parent.verticalCenter
        font: DS.caption; implicitHeight: 24
        text: root.searches[Media.settings.webSearch]; tip: "Where words are searched for"
        Accessible.name: "Search with " + text
        onClicked: choice.popup(engine, 0, engine.height + 4)
        DSMenu {
            id: choice
            Repeater { model: ["youtube", "google"]; DSMenuItem { required property string modelData; text: root.searches[modelData]; checked: Media.settings.webSearch === modelData; onTriggered: Media.settings.webSearch = modelData } }
        }
    }
}
