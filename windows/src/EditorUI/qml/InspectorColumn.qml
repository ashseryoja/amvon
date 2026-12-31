import QtCore
import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// What can be changed about the slide or the selected objects, and the list of objects.
Item {
    id: root
    property var editor: null
    readonly property alias sheet: sheet
    readonly property bool isEmpty: !(sheet.now.count > 0)
    Inspector { id: sheet; editor: root.editor }
    Settings { id: kept; category: "editor"; property real objectsHeight: 180 }
    Item {
        id: head
        width: parent.width; height: 44
        Segments {
            anchors.centerIn: parent
            items: root.isEmpty ? [{ value: "slide", title: "Slide", symbol: "rectangle" }, { value: "build", title: "Builds", symbol: "sparkles.rectangle.stack" }]
                                : [{ value: "text", title: "Text", symbol: "textformat" }, { value: "shape", title: "Shape", symbol: "square.on.circle" }, { value: "build", title: "Builds", symbol: "sparkles.rectangle.stack" }]
            value: sheet.tab; onPicked: v => sheet.choose(v)
        }
    }
    Hairline { id: top; anchors.top: head.bottom; width: parent.width }
    ScrollColumn {
        id: page
        anchors { top: top.bottom; left: parent.left; right: parent.right; bottom: line.top }
        spacing: 0
        Loader {
            Layout.fillWidth: true
            // Leaving a field with Tab or a click still lands its value, so nothing here is taken away too early.
            enabled: sheet.now.hasSlide === true && (root.isEmpty || sheet.now.allLocked !== true || sheet.tab === "shape" || sheet.tab === "build")
            sourceComponent: sheet.tab === "text" ? text : sheet.tab === "shape" ? shape : sheet.tab === "build" ? build : slide
            onSourceComponentChanged: page.contentY = 0
        }
    }
    Component { id: text; TextInspector { sheet: root.sheet } }
    Component { id: shape; ShapeInspector { sheet: root.sheet } }
    Component { id: build; BuildInspector { sheet: root.sheet } }
    Component { id: slide; SlideInspector { sheet: root.sheet } }
    Hairline { id: line; width: parent.width; anchors.bottom: objects.top }
    ResizeGap { z: 1; vertical: false; inverted: true; width: parent.width; anchors.verticalCenter: line.verticalCenter; value: objects.height; from: 90; to: 520; onDragged: v => kept.objectsHeight = v }
    ObjectsPanel { id: objects; editor: root.editor; width: parent.width; anchors.bottom: parent.bottom; height: Math.max(90, Math.min(kept.objectsHeight, root.height - 200)) }
}
