import QtQuick
import Amvon.Design

/// A short number with its unit, for headers and beside sliders.
NumberBox {
    property string label
    implicitWidth: 58; implicitHeight: 28
    leftPadding: 7; rightPadding: unit ? 22 : 7
    font: DS.small; horizontalAlignment: TextInput.AlignRight
    Accessible.name: label
    Tip { text: parent.label; shown: parent.hovered && !parent.activeFocus }
}
