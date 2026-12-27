import QtQuick
import QtQuick.Templates as T
import Amvon.Design

/// One of a few ways that are explained in words: an icon, the words, a check mark.
T.AbstractButton {
    id: root
    property string symbol
    property bool chosen: false
    implicitHeight: Math.max(DS.height.row, words.implicitHeight + 12)
    implicitWidth: 200
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.checked: chosen
    contentItem: Item {
        Symbol { x: DS.space.m; anchors.verticalCenter: parent.verticalCenter; name: root.symbol; size: 15; color: root.chosen ? DS.ink : DS.ink3 }
        Text { id: words; x: 34; anchors.verticalCenter: parent.verticalCenter; width: root.width - 34 - (root.chosen ? 30 : 8); text: root.text; font: DS.body; color: root.chosen ? DS.ink : DS.ink2; wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight }
        Symbol { visible: root.chosen; anchors { right: parent.right; rightMargin: DS.space.m; verticalCenter: parent.verticalCenter } name: "checkmark"; size: 13; color: DS.ink }
    }
    background: Rectangle { radius: DS.radius.s; color: root.chosen ? DS.selected : root.hovered ? DS.hover : "transparent"; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
}
