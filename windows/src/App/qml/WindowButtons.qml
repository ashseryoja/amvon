import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// Minimize, maximize and close as Windows places them, as tall as our bar. The middle one is worked by `FrameWin.cpp`: only so does Windows 11 offer its layouts there.
Row {
    id: root
    required property var window
    readonly property bool maximized: window.visibility === Window.Maximized
    component Key: AbstractButton {
        id: key
        required property string glyph
        required property string label
        property bool over: hovered
        property bool held: down
        width: 46; height: root.height
        focusPolicy: Qt.NoFocus
        Accessible.name: label
        background: Rectangle { color: key.held ? DS.line2 : key.over ? DS.pressed : "transparent" }
        contentItem: Text { text: key.glyph; font.families: ["Segoe Fluent Icons", "Segoe MDL2 Assets"]; font.pixelSize: 10; renderType: Text.NativeRendering; color: root.window.active || key.over ? DS.ink : DS.ink3; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
    }
    Key { glyph: "\uE921"; label: "Minimize"; onClicked: root.window.showMinimized() }
    Key { objectName: "maximize"; glyph: root.maximized ? "\uE923" : "\uE922"; label: root.maximized ? "Restore" : "Maximize"; onClicked: root.maximized ? root.window.showNormal() : root.window.showMaximized() }
    Key { glyph: "\uE8BB"; label: "Close"; onClicked: root.window.close() }
}
