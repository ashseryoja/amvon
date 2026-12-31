import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design

/// Adding objects on the left, help for the canvas on the right.
Item {
    id: root
    property var editor: null
    property alias extra: extras.data
    readonly property string tool: editor ? editor.tool : "select"
    function use(name) { editor.tool = tool === name ? "select" : name }
    implicitHeight: 44
    enabled: editor !== null
    CanvasTools { id: tools; editor: root.editor }
    RowLayout {
        anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.m }
        spacing: 2
        IconButton { symbol: "textformat"; label: "Add text"; onClicked: tools.addText() }
        IconButton { id: shapes; symbol: "square.on.circle"; label: "Add a shape"; onClicked: shapeMenu.show(tools.shapes(), shapes); CommandMenu { id: shapeMenu; onChosen: id => tools.addShape(id) } }
        IconButton { symbol: "point.topleft.down.to.point.bottomright.curvepath"; label: "Draw with points"; active: root.tool === "pen"; onClicked: root.use("pen") }
        IconButton { symbol: "scribble"; label: "Draw freehand"; active: root.tool === "freehand"; onClicked: root.use("freehand") }
        IconButton { symbol: "photo.badge.plus"; label: "Add image or video"; onClicked: App.choose({ title: "Add image or video", kinds: ["image", "video"], many: true }, urls => tools.addFiles(urls)) }
        Text { visible: root.tool === "pen"; Layout.leftMargin: DS.space.m; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); text: "Click for corners, drag for curves. Return finishes."; font: DS.small; color: DS.ink3; elide: Text.ElideRight }
        Item { Layout.fillWidth: true; Layout.minimumWidth: DS.space.m }
        RowLayout { id: extras; Layout.rightMargin: children.length ? DS.space.s : 0; spacing: DS.space.s }
        AbstractButton {
            id: zoom
            implicitWidth: Math.max(44, percent.implicitWidth + 8); implicitHeight: DS.height.control
            focusPolicy: Qt.TabFocus
            Accessible.name: "Zoom"; Accessible.description: percent.text
            onClicked: zoomMenu.show([{ id: 0, title: "Fit slide", key: Fonts.main + "0" }, { line: true }].concat([0.25, 0.5, 0.75, 1, 1.5, 2, 4].map(z => ({ id: z, title: z * 100 + " %" }))), zoom)
            contentItem: Text { id: percent; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: Math.round((root.editor ? root.editor.zoom : 1) * 100) + " %"; font: DS.small; color: zoom.hovered ? DS.ink : DS.ink2 }
            background: Rectangle { radius: DS.radius.s; color: "transparent"; border.color: DS.line3; border.width: zoom.visualFocus ? 1 : 0 }
            Tip { text: "Zoom"; shown: zoom.hovered && !zoomMenu.visible }
            CommandMenu { id: zoomMenu; onChosen: id => root.editor.requestZoom(Number(id)) }
        }
        IconButton { id: grid; symbol: "grid"; label: "Grid, guides and rulers"; active: options.visible; onClicked: options.open(); Popover { id: options; contentItem: CanvasSettings { tools: tools } } }
    }
}
