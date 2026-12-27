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
    Settings { category: "MainWindow"; property alias x: root.x; property alias y: root.y; property alias width: root.width; property alias height: root.height }
    function openMenu() { shell.openMenu() }
    Shell { id: shell; anchors.fill: parent; buttonsLeft: root.buttonsLeft; buttonsRight: root.buttonsRight }
}
