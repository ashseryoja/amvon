import QtQuick
/// Right click in a text field.
DSMenu {
    id: root
    property var field
    DSMenuItem { text: "Cut"; key: Fonts.main + "X"; enabled: root.field && root.field.selectedText !== "" && !root.field.readOnly; onTriggered: root.field.cut() }
    DSMenuItem { text: "Copy"; key: Fonts.main + "C"; enabled: root.field && root.field.selectedText !== ""; onTriggered: root.field.copy() }
    DSMenuItem { text: "Paste"; key: Fonts.main + "V"; enabled: root.field && root.field.canPaste; onTriggered: root.field.paste() }
    DSMenuSeparator {}
    DSMenuItem { text: "Select all"; key: Fonts.main + "A"; onTriggered: root.field.selectAll() }
}
