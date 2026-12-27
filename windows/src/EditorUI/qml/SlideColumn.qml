import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Render

/// The slides at the left of the canvas.
Item {
    id: root
    property var editor: null
    SlideList { id: slides; editor: root.editor }
    PanelHeader {
        id: head
        width: parent.width
        title: "Slides"; detail: list.count
        IconButton { visible: slides.canAdd; symbol: "plus"; label: "Add slide"; onClicked: root.editor.addSlide() }
    }
    ListView {
        id: list
        anchors { top: head.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: DS.space.l; rightMargin: DS.space.l }
        clip: true; reuseItems: true; boundsBehavior: Flickable.StopAtBounds
        spacing: DS.space.m; bottomMargin: DS.space.l
        cacheBuffer: 400
        model: slides.rows
        ScrollBar.vertical: SlimScrollBar { parent: root; anchors { top: list.top; right: parent.right; bottom: list.bottom } }
        WheelScroll { flickable: list }
        function reveal(middle) { if (slides.current >= 0) positionViewAtIndex(slides.current, middle ? ListView.Center : ListView.Contain) }
        Component.onCompleted: Qt.callLater(reveal, true)
        Connections { target: slides; function onCurrentChanged() { Qt.callLater(list.reveal, false) } }
        delegate: AbstractButton {
            id: cell
            required property int index
            required property string key
            required property int number
            required property string name
            required property string section
            required property color color
            required property var slide
            required property real ratio
            required property bool isOn
            required property bool isTight
            required property bool isShown
            readonly property real lead: section !== "" ? 20 + (index ? DS.space.s : 0) : 0
            width: ListView.view.width
            implicitHeight: lead + picture.height + 3 + 16
            focusPolicy: Qt.NoFocus
            Accessible.name: "Slide " + number + (name ? " " + name : "")
            Accessible.selected: isShown
            onClicked: root.editor.show(key)
            contentItem: Item {
                Rectangle { id: dot; visible: cell.section !== "" && cell.color.a > 0; y: cell.lead - 14; width: 7; height: 7; radius: 3.5; color: cell.color }
                Text { visible: cell.section !== ""; x: dot.visible ? 13 : 0; y: cell.lead - 19; width: parent.width - x; text: cell.section; font: DS.small; color: DS.ink2; elide: Text.ElideRight }
                Card {
                    id: picture
                    y: cell.lead; width: parent.width; height: Math.round(width * cell.ratio)
                    selected: cell.isShown; opacity: cell.isOn ? 1 : 0.32
                    Rectangle { anchors.fill: parent; radius: DS.radius.m; color: DS.bg }
                    SlideThumbnail { anchors.fill: parent; radius: DS.radius.m; slide: cell.slide }
                }
                RowLayout {
                    anchors { top: picture.bottom; topMargin: 3 } width: parent.width; height: 16; spacing: DS.space.xs; opacity: cell.isOn ? 1 : 0.32
                    Text { text: cell.number; font: DS.caption; color: DS.ink3 }
                    Text { Layout.fillWidth: true; text: cell.name; font: DS.caption; color: DS.ink2; elide: Text.ElideRight }
                    Symbol { id: warning; visible: cell.isTight; name: "exclamationmark.triangle"; size: 12; color: DS.warn; Accessible.role: Accessible.Graphic; Accessible.name: "Text does not fit its box"; HoverHandler { id: over } Tip { text: "Text does not fit its box"; shown: over.hovered } }
                }
            }
            TapHandler { acceptedButtons: Qt.RightButton; onTapped: root.openMenu(cell) }
        }
    }
    property string target
    property string targetName
    function openMenu(cell) {
        if (!slides.canAdd) return
        target = cell.key; targetName = cell.name
        const n = cell.index
        let l = [{ id: "add", title: "Add slide after" }, { id: "copyOf", title: "Duplicate slide" }]
        if (slides.canCopy) l.push({ id: "copy", title: "Copy slide" })
        l.push({ id: "paste", title: "Paste after", enabled: slides.canPaste() })
        if (slides.canArrange) l.push({ id: "rename", title: "Rename…" }, { id: "up", title: "Move up", enabled: n > 0 }, { id: "down", title: "Move down", enabled: n < list.count - 1 })
        l.push({ line: true }, { id: "delete", title: "Delete slide", danger: true, enabled: list.count > 1 })
        menu.show(l)
    }
    CommandMenu {
        id: menu
        onChosen: id => {
            const t = root.target
            if (id === "add") slides.add(t); else if (id === "copyOf") slides.add(t, true); else if (id === "copy") slides.copy(t); else if (id === "paste") slides.paste(t)
            else if (id === "up") slides.move(t, -1); else if (id === "down") slides.move(t, 1); else if (id === "delete") slides.remove(t); else if (id === "rename") naming.ask(root.targetName)
        }
    }
    NameDialog { id: naming; heading: "Slide name"; button: "Rename"; onNamed: n => slides.rename(root.target, n) }
}
