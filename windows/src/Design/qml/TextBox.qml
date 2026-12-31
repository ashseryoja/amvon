import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

/// A line of text to type in. `onEditingFinished` or `onTextEdited` as in Qt's TextField; `symbol` puts an icon at its start.
TextField {
    id: root
    property string symbol
    property bool isWrong: false
    property real radius: DS.radius.s
    implicitHeight: DS.height.control
    implicitWidth: 160
    leftPadding: symbol ? 30 : DS.space.m; rightPadding: DS.space.m; topPadding: 0; bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    font: DS.body
    color: DS.ink
    placeholderTextColor: DS.ink4
    selectionColor: "#ffffff"; selectedTextColor: "#000000"
    selectByMouse: true
    background: Rectangle {
        radius: root.radius; color: DS.well; border.color: root.isWrong ? DS.bad : root.activeFocus ? DS.line3 : DS.line
        Symbol { visible: root.symbol !== ""; x: 9; anchors.verticalCenter: parent.verticalCenter; name: root.symbol; size: root.implicitHeight < DS.height.control ? 12 : 14; color: DS.ink3 }
    }
    ContextMenu.menu: TextMenu { field: root }
}
