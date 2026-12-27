import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// Masks cover parts of a screen. A mask is a slide drawn over everything, usually black shapes.
RowLayout {
    id: root
    readonly property var page: Setup.masks
    readonly property var mask: page.mask
    readonly property var part: page.part
    readonly property bool hasPart: !!part.id
    spacing: 0
    SideList {
        Layout.preferredWidth: 226; Layout.minimumWidth: 226; Layout.maximumWidth: 226; Layout.fillHeight: true
        title: "Masks"; model: root.page.masks; rowMenu: "mask"
        IconMenu { symbol: "plus"; label: "Add a mask"; name: "newMask" }
        trailing: Symbol { visible: !!parent.row.used; name: "square.3.layers.3d"; size: 14; color: DS.ink3; HoverHandler { id: over } Tip { text: "Used in a Look"; shown: over.hovered } }
        onPicked: id => root.page.choose(id)
        onRemoved: (id, name) => root.remove(id, name)
    }
    Hairline { vertical: true }
    EmptyState {
        visible: !root.mask.id; Layout.fillWidth: true; Layout.fillHeight: true
        symbol: "circle.dashed"; title: "No masks yet"; hint: "A mask covers parts of a screen, for a round wall, a frame or half a projector."
        DSButton { kind: "primary"; text: "Round opening"; onClicked: root.page.addRound() }
        DSButton { kind: "outline"; text: "Empty mask"; onClicked: root.page.addEmpty() }
    }
    ColumnLayout {
        visible: !!root.mask.id
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: DS.space.xl
        spacing: DS.space.m
        RowLayout {
            Layout.fillWidth: true; spacing: DS.space.s
            NameBox { implicitWidth: 200; Layout.fillWidth: true; Layout.minimumWidth: 100; Layout.maximumWidth: implicitWidth; name: root.mask.name || ""; onRenamed: t => root.page.rename(t) }
            Item { Layout.fillWidth: true }
            IconMenu { symbol: "plus"; label: "Add to this mask"; name: "newPart" }
            DSButton { visible: root.page.canEditSlide; kind: "outline"; text: "Open in slide editor"; onClicked: root.page.openInEditor() }
        }
        CanvasRoom {
            Layout.fillWidth: true; Layout.fillHeight: true
            canvas: Qt.size(root.mask.width || 1920, root.mask.height || 1080)
            below: Text { Layout.fillWidth: true; text: root.mask.isEmpty ? "Add a cover or an opening." : "The stripes stand for the picture. Black is hidden from the audience."; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
            Boxes {
                anchors.fill: parent
                label: "Parts of the mask"; model: root.page.boxes; canvas: Qt.size(root.mask.width || 1920, root.mask.height || 1080); selected: root.part.id || ""
                onPicked: id => root.page.choosePart(id)
                onMoved: (id, f) => root.page.movePart(id, f)
                onRemoved: id => root.page.removePart(id)
                MaskPicture { anchors.fill: parent; slide: root.page.slide }
            }
        }
    }
    Hairline { visible: !!root.mask.id; vertical: true }
    ScrollColumn {
        visible: !!root.mask.id
        Layout.preferredWidth: 252; Layout.minimumWidth: 252; Layout.maximumWidth: 252; Layout.fillHeight: true
        inset: DS.space.l; spacing: DS.space.m
        ColumnLayout {
            visible: !root.hasPart; spacing: DS.space.m; Layout.fillWidth: true
            SectionLabel { text: "Used on" }
            ColumnLayout { spacing: 0; Layout.fillWidth: true; Repeater {
                model: root.page.screens
                Toggle { required property var row; Layout.fillWidth: true; implicitHeight: 18 + DS.space.s; text: row.name; checked: row.on; onToggled: { root.page.use(row.id, checked); checked = Qt.binding(() => row.on) } }
            } }
            Text { Layout.fillWidth: true; text: "This changes the Look in use, “" + root.page.lookName + "”."; font: DS.caption; color: DS.ink3; wrapMode: Text.Wrap }
            SectionLabel { visible: root.page.parts.count > 0; Layout.topMargin: DS.space.m; text: "Parts" }
            Repeater { model: root.page.parts; ListRow { required property var row; Layout.leftMargin: -DS.space.s; Layout.rightMargin: -DS.space.s; focusPolicy: Qt.TabFocus; text: row.name; Accessible.name: row.name; onClicked: root.page.choosePart(row.id) } }
        }
        ColumnLayout {
            visible: root.hasPart; spacing: DS.space.m; Layout.fillWidth: true
            readonly property bool isPicture: root.part.kind === "Picture"
            id: fields
            SectionLabel { text: root.part.kind || "" }
            Segments { visible: !fields.isPicture && root.part.shape >= 0; iconsOnly: true; items: root.page.shapes; value: root.part.shape; onPicked: v => root.page.put("shape", v) }
            Field { visible: !fields.isPicture; title: "Colour"; ColorWell { label: "Colour"; color: root.part.color || "#000000"; onPicked: c => root.page.put("color", c) } }
            Text { visible: fields.isPicture; Layout.fillWidth: true; text: "Transparent parts of the picture show the screen."; font: DS.caption; color: DS.ink3; wrapMode: Text.Wrap }
            Advice { visible: !!root.part.isMissing; text: "The file is missing" }
            Field { title: "Opacity"; SlimSlider { label: "Opacity"; value: root.part.opacity === undefined ? 1 : root.part.opacity; onMoved: root.page.put("opacity", value) } }
            Field { visible: root.part.kind !== "Opening"; title: "Soft edge"; SlimSlider { label: "Soft edge"; value: root.part.softEdge || 0; onMoved: root.page.put("softEdge", value) } }
            Field { title: "Turn"; Num { implicitWidth: 56; label: "Degrees"; from: -360; to: 360; value: root.part.turn || 0; onChanged: v => root.page.put("turn", v) } }
            SectionLabel { Layout.topMargin: DS.space.m; text: "Place" }
            PlaceFields { frame: root.part; onPut: (f, v) => root.page.put(f, v) }
            DSButton { kind: "outline"; text: "Cover the whole screen"; onClicked: root.page.coverAll() }
            RowLayout {
                spacing: DS.space.xs
                IconButton { symbol: "square.3.layers.3d.top.filled"; label: "Bring forward"; enabled: !root.part.isLast; onClicked: root.page.shift(1) }
                IconButton { symbol: "square.3.layers.3d.bottom.filled"; label: "Send back"; enabled: !root.part.isFirst; onClicked: root.page.shift(-1) }
                IconButton { symbol: "trash"; label: "Remove"; onClicked: root.page.removePart(root.part.id) }
            }
        }
    }
    function remove(id, name) { ask.ask("Delete “" + name + "”?", "Screens that use it are no longer covered. This cannot be undone.", "Delete", () => root.page.remove(id)) }
    Ask { id: ask }
    FileDialog { id: file; title: "Choose a picture with transparent parts, for example a PNG."; nameFilters: ["Pictures (*.png *.jpg *.jpeg *.webp *.gif *.tif *.tiff *.bmp *.heic *.svg)"]; onAccepted: root.page.addPicture(selectedFile) }
    Modal {
        id: failure
        property string detail
        width: 380
        Text { x: DS.space.xxl; width: failure.width - 2 * DS.space.xxl; text: failure.detail; font: DS.body; color: DS.ink3; wrapMode: Text.Wrap }
        footer: DSButton { kind: "primary"; text: "OK"; focus: true; onClicked: failure.close() }
    }
    Connections {
        target: root.page
        function onAskDelete(id, name) { root.remove(id, name) }
        function onAskPicture() { file.open() }
        function onFailed(title, text) { failure.title = title; failure.detail = text; failure.open() }
    }
}
