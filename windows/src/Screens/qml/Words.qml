import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// Several lines to type in, four of them seen at once. `onTyped: t => …`
Flickable {
    id: root
    property string words
    property string label: "Text"
    signal typed(string words)
    implicitHeight: Math.min(area.implicitHeight, 84)
    contentWidth: width; contentHeight: area.implicitHeight
    clip: true; boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: SlimScrollBar {}
    TextArea.flickable: TextArea {
        id: area
        leftPadding: DS.space.m; rightPadding: DS.space.m; topPadding: 6; bottomPadding: 6
        font: DS.body; color: DS.ink; selectionColor: DS.ink; selectedTextColor: DS.bg; selectByMouse: true
        wrapMode: TextArea.Wrap; textFormat: TextEdit.PlainText
        Accessible.name: root.label
        KeyNavigation.priority: KeyNavigation.BeforeItem
        Keys.onTabPressed: nextItemInFocusChain().forceActiveFocus(Qt.TabFocusReason)
        Binding { target: area; property: "text"; value: root.words; when: !area.activeFocus; restoreMode: Binding.RestoreNone }
        onTextChanged: if (activeFocus && text !== root.words) root.typed(text)
        background: Rectangle { radius: DS.radius.s; color: DS.well; border.color: area.activeFocus ? DS.line3 : DS.line }
        ContextMenu.menu: TextMenu { field: area }
    }
}
