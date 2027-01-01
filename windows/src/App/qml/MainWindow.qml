import QtQuick
import Amvon.Core
import Amvon.Design

AppWindow {
    id: root
    title: "Amvon"
    bar: 48
    width: 1440; height: 860
    minimumWidth: shell.smallestWidth; minimumHeight: shell.smallestHeight
    WindowPlace { name: "MainWindow"; window: root }
    function openMenu() { shell.openMenu() }
    /// Whether to quit: see `Leaving`.
    signal answered(bool quits)
    function ask(question, detail, action) { leaving.ask(question, detail, action, () => root.answered(true)) }
    Ask { id: leaving; onClosed: root.answered(false) }
    Shell { id: shell; anchors.fill: parent; buttonsLeft: root.buttonsLeft; buttonsRight: root.buttonsRight }
}
