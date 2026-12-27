import QtQuick
import QtQuick.Window
import Amvon.Design

/// Text that is only taken over when typing ends; anything unreadable goes back to what it was.
/// `read` gives nothing for what it does not understand. `atOnce`: for forms with a button at the end, what is typed counts at once.
TextBox {
    id: root
    property var value
    property var write: v => String(v)
    property var read: s => s
    property string label
    property bool atOnce: false
    signal taken(var value)
    implicitWidth: 90
    horizontalAlignment: TextInput.AlignRight
    Accessible.name: label
    function understood(s) { const v = read(s); return v === undefined || v === null ? undefined : v }
    function commit() { const v = understood(text); if (v !== undefined && v !== value) taken(v); text = write(value); isWrong = false }
    Component.onCompleted: text = write(value)
    onValueChanged: if (!activeFocus || understood(text) !== value) text = write(value)
    onTextEdited: { const v = understood(text); isWrong = text !== "" && v === undefined; if (atOnce && v !== undefined && v !== value) taken(v) }
    onEditingFinished: commit()
    Window.onActiveChanged: if (!Window.active && activeFocus) commit()
    Tip { text: root.label; shown: root.hovered && !root.activeFocus }
}
