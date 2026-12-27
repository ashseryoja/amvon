import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Amvon.Design

/// The time of a cue in the list: click to change it. What cannot be read goes back to what it was.
TextField {
    id: root
    property string value
    signal taken(string text)
    function commit() { if (text !== value) taken(text); text = value }
    implicitHeight: DS.height.control; padding: 0; leftPadding: 0; rightPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    font.family: DS.body.family; font.pixelSize: DS.body.pixelSize; font.features: ({ "tnum": 1 })
    color: DS.ink; selectionColor: "#ffffff"; selectedTextColor: "#000000"; selectByMouse: true
    background: null
    Accessible.name: "Time"
    Component.onCompleted: text = value
    onValueChanged: text = value
    onEditingFinished: commit()
    Window.onActiveChanged: if (!Window.active && activeFocus) commit()
    ContextMenu.menu: TextMenu { field: root }
}
