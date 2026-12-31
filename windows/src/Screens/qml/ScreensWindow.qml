import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Screens

/// One window for everything about screens, so the bar needs one button.
FocusScope {
    id: root
    readonly property real preferredWidth: 1000
    readonly property real preferredHeight: 680
    readonly property var sections: [{ value: "screens", title: "Screens", symbol: "display.2" }, { value: "looks", title: "Looks", symbol: "square.3.layers.3d" }, { value: "stage", title: "Stage layouts", symbol: "music.mic" }, { value: "masks", title: "Masks", symbol: "circle.dashed" }]
    focus: true
    // Smaller than this, the columns of a page have no room beside each other.
    Binding { target: root.Window.window; when: root.Window.window !== null; property: "minimumWidth"; value: 920; restoreMode: Binding.RestoreNone }
    Binding { target: root.Window.window; when: root.Window.window !== null; property: "minimumHeight"; value: 500; restoreMode: Binding.RestoreNone }
    Component.onDestruction: Setup.identifying = false
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Segments { Layout.alignment: Qt.AlignHCenter; Layout.topMargin: DS.space.m; Layout.bottomMargin: DS.space.m; items: root.sections; value: Setup.section; onPicked: v => Setup.section = v }
        Hairline {}
        Loader {
            Layout.fillWidth: true; Layout.fillHeight: true
            source: ({ screens: "ScreensPage.qml", looks: "LooksPage.qml", stage: "StagePage.qml", masks: "MasksPage.qml" })[Setup.section] || ""
        }
    }
    WindowUndo { undo: Setup.undo }
    // Only what somebody sees right now is asked about.
    Ask { id: ask }
    Connections { target: Setup; function onAsking(name, why) { ask.ask("Delete “" + name + "”?", why, "Delete", () => Setup.confirm()) } }
    // Ctrl+Tab goes on to the next page.
    function turn(by) { const i = sections.findIndex(s => s.value === Setup.section); Setup.section = sections[(i + by + sections.length) % sections.length].value }
    Shortcut { sequences: ["Ctrl+Tab"]; onActivated: root.turn(1) }
    Shortcut { sequences: ["Ctrl+Shift+Tab"]; onActivated: root.turn(-1) }
    // A click on empty ground ends typing.
    TapHandler { onTapped: root.forceActiveFocus() }
}
