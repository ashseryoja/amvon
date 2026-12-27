import QtQuick
import QtQuick.Window
import Amvon.Design

/// A number field that is taken over when typing ends, so half-typed ports do nothing.
TextBox {
    id: root
    property int port
    signal picked(int port)
    function commit() { const p = Number(text); if (Number.isInteger(p) && p >= 1024 && p <= 65535) { if (p !== port) picked(p) } text = String(port) }
    implicitWidth: 76
    horizontalAlignment: TextInput.AlignRight
    inputMethodHints: Qt.ImhDigitsOnly
    Accessible.name: "Port"
    Component.onCompleted: text = String(port)
    onPortChanged: text = String(port)
    onEditingFinished: commit()
    Window.onActiveChanged: if (!Window.active && activeFocus) commit()
    Tip { text: "A number from 1024 to 65535"; shown: root.hovered && !root.activeFocus }
}
