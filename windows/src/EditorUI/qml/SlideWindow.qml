import QtQuick

/// The window with the full editor for one slide kept somewhere else, such as a prop or a mask.
Item {
    id: root
    required property var editor
    readonly property real preferredWidth: 1060
    readonly property real preferredHeight: 680
    EditorPanes { anchors.fill: parent; editor: root.editor }
}
