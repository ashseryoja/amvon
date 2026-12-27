import QtCore
import QtQuick
import Amvon.Core
import Amvon.Design

/// The page “Edit”: slides, canvas, inspector.
Item {
    id: root
    readonly property alias editor: keeper.editor
    EditorKeeper { id: keeper }
    Settings { id: kept; category: "editor"; property real slidesWidth: 190 }
    EmptyState {
        visible: keeper.editor === null; anchors.fill: parent; symbol: "square.and.pencil"; title: "No presentation open"; hint: "Choose one in Show, then come back to edit it."
        DSButton { kind: "primary"; text: "Go to Show"; onClicked: App.ui.mode = "show" }
    }
    Item {
        visible: keeper.editor !== null; anchors.fill: parent
        SlideColumn { id: slides; editor: keeper.editor; width: kept.slidesWidth; height: parent.height }
        Hairline { id: line; vertical: true; x: slides.width; height: parent.height }
        ResizeGap { z: 1; anchors.horizontalCenter: line.horizontalCenter; height: parent.height; value: slides.width; from: 140; to: 320; onDragged: v => kept.slidesWidth = v }
        EditorPanes { anchors { left: line.right; right: parent.right } height: parent.height; editor: keeper.editor }
    }
}
