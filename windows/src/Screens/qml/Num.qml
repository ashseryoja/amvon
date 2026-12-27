import QtQuick
import Amvon.Design

/// A number in a row of settings: digits at the right, its name as a tip. `onChanged: v => …`
NumberBox {
    id: root
    property string label
    horizontalAlignment: TextInput.AlignRight
    Accessible.name: label
    Tip { text: root.label; shown: root.hovered && !root.activeFocus }
}
