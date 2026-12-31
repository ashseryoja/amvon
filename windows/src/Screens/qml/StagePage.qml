import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render
import Amvon.Screens

/// What the people on stage see: the layouts, one of them with its boxes, and the settings of the chosen box.
RowLayout {
    id: root
    readonly property var page: Setup.stage
    readonly property var layout: page.layout
    readonly property var box: page.box
    readonly property bool hasBox: !!box.id
    spacing: 0
    Component.onCompleted: page.active = true
    Component.onDestruction: page.active = false
    SideList {
        Layout.preferredWidth: 226; Layout.minimumWidth: 226; Layout.maximumWidth: 226; Layout.fillHeight: true
        title: "Layouts"; model: root.page.layouts; rowMenu: "layout"
        IconMenu { symbol: "plus"; label: "Add a layout"; name: "newLayout" }
        onPicked: id => root.page.choose(id)
        onRemoved: (id, name) => root.remove(id, name)
        trailing: Symbol { visible: parent.row.shownOn !== ""; name: "display"; size: 14; color: DS.ink3; HoverHandler { id: over } Tip { text: "Shown on " + parent.parent.row.shownOn; shown: over.hovered } }
    }
    Hairline { vertical: true }
    EmptyState {
        visible: !root.layout.id; Layout.fillWidth: true; Layout.fillHeight: true
        symbol: "music.mic"; title: "No layouts yet"; hint: "A layout says what the people on stage see: words, notes, timers and the clock."
        DSButton { kind: "primary"; text: "Add three to start with"; onClicked: root.page.addBuiltIn() }
    }
    ColumnLayout {
        visible: !!root.layout.id
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: DS.space.xl
        spacing: DS.space.m
        RowLayout {
            Layout.fillWidth: true; spacing: DS.space.s
            NameBox { implicitWidth: 200; Layout.fillWidth: true; Layout.minimumWidth: 100; Layout.maximumWidth: implicitWidth; name: root.layout.name || ""; onRenamed: t => root.page.put("name", t) }
            Item { Layout.fillWidth: true }
            IconMenu { symbol: "plus"; label: "Add a box"; name: "newBox" }
            IconMenu { symbol: "ellipsis"; label: "More"; name: "layoutMore" }
        }
        CanvasRoom {
            Layout.fillWidth: true; Layout.fillHeight: true
            canvas: Qt.size(root.layout.width || 1920, root.layout.height || 1080)
            below: RowLayout {
                spacing: DS.space.xs
                IconButton { visible: root.hasBox; symbol: "square.3.layers.3d.top.filled"; label: "Bring forward"; enabled: !root.box.isLast; onClicked: root.page.shiftBox(1) }
                IconButton { visible: root.hasBox; symbol: "square.3.layers.3d.bottom.filled"; label: "Send back"; enabled: !root.box.isFirst; onClicked: root.page.shiftBox(-1) }
                IconButton { visible: root.hasBox; symbol: "plus.square.on.square"; label: "Duplicate box"; onClicked: root.page.duplicateBox() }
                IconButton { visible: root.hasBox; symbol: "trash"; label: "Remove box"; onClicked: root.page.removeBox(root.box.id) }
                Text { visible: !root.hasBox; Layout.fillWidth: true; text: root.layout.isEmpty ? "Add a box to start." : "Drag boxes to place them, or use the arrow keys."; font: DS.small; color: DS.ink3; elide: Text.ElideRight }
                Item { visible: root.hasBox; Layout.fillWidth: true }
            }
            BoxCanvas {
                anchors.fill: parent
                label: "Boxes of the layout"; boxes: root.page.boxes.values; removable: true; canvas: Qt.size(root.layout.width || 1920, root.layout.height || 1080); selected: root.box.id || ""
                onPicked: id => root.page.chooseBox(id)
                onMoved: (id, f) => root.page.moveBox(id, f)
                onRemoved: id => root.page.removeBox(id)
                StagePreview { anchors.fill: parent; layout: root.page.shown }
            }
        }
    }
    Hairline { visible: !!root.layout.id; vertical: true }
    ScrollColumn {
        visible: !!root.layout.id
        Layout.preferredWidth: 252; Layout.minimumWidth: 252; Layout.maximumWidth: 252; Layout.fillHeight: true
        inset: DS.space.l; spacing: DS.space.m
        ColumnLayout {
            visible: !root.hasBox; spacing: DS.space.m; Layout.fillWidth: true
            SectionLabel { text: "Shown on" }
            Text { visible: root.page.screens.count === 0; Layout.fillWidth: true; text: "There is no stage screen yet."; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
            DSButton { visible: root.page.screens.count === 0; kind: "outline"; text: "Set up screens"; onClicked: Setup.section = "screens" }
            Repeater {
                model: root.page.screens
                AbstractButton {
                    id: use
                    required property var row
                    Layout.fillWidth: true; implicitHeight: DS.height.control
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.RadioButton; Accessible.name: row.name; Accessible.checked: row.on
                    onClicked: if (!row.on) root.page.assign(row.id)
                    contentItem: RowLayout {
                        Text { Layout.fillWidth: true; text: use.row.name; font: DS.body; color: DS.ink; elide: Text.ElideRight }
                        Symbol { name: use.row.on ? "checkmark.circle.fill" : "circle"; size: 15; color: use.row.on ? DS.ink : use.hovered ? DS.ink2 : DS.ink4 }
                    }
                    background: Rectangle { x: -DS.space.s; width: parent.width + 2 * DS.space.s; radius: DS.radius.s; color: "transparent"; border.color: DS.line3; border.width: use.visualFocus ? 1 : 0 }
                }
            }
            SectionLabel { Layout.topMargin: DS.space.m; text: "Layout" }
            Field { title: "Size"; NumberBox { implicitWidth: 58; label: "Width"; from: 16; to: 16384; value: root.layout.width || 0; onChanged: v => root.page.put("width", v) } Times {} NumberBox { implicitWidth: 58; label: "Height"; from: 16; to: 16384; value: root.layout.height || 0; onChanged: v => root.page.put("height", v) } }
            Field { title: "Background"; ColorWell { label: "Background"; color: root.layout.background || "#000000"; onPicked: c => root.page.put("background", c) } }
        }
        ColumnLayout {
            visible: root.hasBox; spacing: DS.space.m; Layout.fillWidth: true
            SectionLabel { text: "Shows" }
            SetupChoice { Layout.fillWidth: true; label: "Shows"; name: "boxContent"; text: root.box.title || "" }
            WordsBox { visible: !!root.box.isTyped; Layout.fillWidth: true; words: root.box.text || ""; onTyped: t => root.page.putBox("text", t) }
            ColumnLayout {
                visible: !!root.box.showsWords; Layout.fillWidth: true; spacing: DS.space.m
                SectionLabel { Layout.topMargin: DS.space.m; text: "Text" }
                FontField { Layout.fillWidth: true; family: root.box.family || ""; onPicked: f => root.page.putBox("family", f) }
                SetupChoice { visible: (root.box.faces || []).length > 1; Layout.fillWidth: true; label: "Style"; name: "boxFace"; text: { for (const f of root.box.faces || []) if (f.value === root.box.face) return f.title; return "Regular" } }
                TextFitFields { Layout.fillWidth: true; fit: root.box.fit; onTaken: c => root.page.setFit(c) }
                Field { title: "Colour"; ColorWell { label: "Colour"; color: root.box.color || "#ffffff"; onPicked: c => root.page.putBox("color", c) } }
                Segments { iconsOnly: true; items: [{ value: 0, title: "Left", symbol: "text.alignleft" }, { value: 2, title: "Centre", symbol: "text.aligncenter" }, { value: 1, title: "Right", symbol: "text.alignright" }]; value: root.box.alignment; onPicked: v => root.page.putBox("alignment", v) }
            }
            SectionLabel { Layout.topMargin: DS.space.m; text: "Place" }
            PlaceFields { frame: root.box; onPut: (f, v) => root.page.putBox(f, v) }
        }
    }
    function remove(id, name) { ask.ask("Delete “" + name + "”?", "Stage screens that use it show the first layout instead. This cannot be undone.", "Delete", () => root.page.remove(id)) }
    Ask { id: ask }
    Connections { target: root.page; function onAskDelete(id, name) { root.remove(id, name) } }
}
