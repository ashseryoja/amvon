import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

/// Everything about one object of a prop or of the timer look.
ColumnLayout {
    id: root
    required property SlideEdit edit
    property Questions questions
    readonly property var o: edit.object
    readonly property bool isDigits: o.kind === "digits"
    readonly property bool hasText: isDigits || o.kind === "text"
    Layout.fillWidth: true
    spacing: DS.space.m
    function set(name, value) { edit.set(name, value) }

    // MARK: Text
    SectionLabel { text: root.isDigits ? "Digits" : o.kind === "text" ? "Text" : o.kind === "picture" ? "Picture" : "Shape" }
    ColumnLayout {
        visible: root.hasText; Layout.fillWidth: true; spacing: DS.space.m
        Select { visible: !root.isDigits; Layout.fillWidth: true; Accessible.description: "Shows"; items: root.edit.sources; value: root.o.source; placeholder: "Other live text"; onPicked: v => root.set("source", v) }
        ScrollView {
            visible: !root.isDigits && root.o.source === "typed"; Layout.fillWidth: true
            implicitHeight: Math.min(100, Math.max(48, words.implicitHeight))
            TextArea {
                id: words
                font: DS.body; color: DS.ink; wrapMode: TextEdit.Wrap; selectByMouse: true; selectionColor: DS.ink; selectedTextColor: DS.bg
                leftPadding: DS.space.m; rightPadding: DS.space.m; topPadding: DS.space.m; bottomPadding: DS.space.m
                Accessible.name: "Text"
                placeholderText: "Text"; placeholderTextColor: DS.ink4
                background: Rectangle { radius: DS.radius.s; color: DS.well; border.color: words.activeFocus ? DS.line3 : DS.line }
                Binding { target: words; property: "text"; value: root.o.text || ""; when: !words.activeFocus; restoreMode: Binding.RestoreNone }
                onTextChanged: if (activeFocus && text !== root.o.text) root.set("text", text)
                Keys.onTabPressed: nextItemInFocusChain().forceActiveFocus(Qt.TabFocusReason)
                ContextMenu.menu: TextMenu { field: words }
            }
        }
        PickList {
            Layout.fillWidth: true; label: "Font"; shown: root.o.font || ""; value: root.o.font; prompt: "Find a font"
            find: words => { const w = words.trim().toLowerCase(); return root.edit.fonts.filter(f => f.toLowerCase().includes(w)).map(f => ({ value: f, title: f })) }
            onPicked: v => root.set("font", v)
        }
        SizeFields { fit: root.o.fit || { fills: false, size: 80, smallest: null, largest: null, isEven: true }; shown: root.o.shown || 0; fits: root.o.fitsBox !== false; onTaken: c => root.edit.setFit(c) }
        RowLayout {
            spacing: DS.space.s
            Segments { iconsOnly: true; items: [{ value: 0, title: "Left", symbol: "text.alignleft" }, { value: 1, title: "Centre", symbol: "text.aligncenter" }, { value: 2, title: "Right", symbol: "text.alignright" }]; value: root.o.alignment; onPicked: v => root.set("alignment", v) }
            IconButton { symbol: "bold"; label: "Bold"; active: root.o.bold === true; onClicked: root.set("bold", !root.o.bold) }
            Item { Layout.fillWidth: true }
            ColorWell { label: "Text colour"; color: root.o.color || "#ffffff"; onPicked: c => root.set("color", c) }
        }
        Toggle { Layout.fillWidth: true; text: "Shadow"; checked: root.o.shadow === true; onToggled: root.set("shadow", checked) }
    }

    // MARK: Picture
    RowLayout {
        visible: root.o.kind === "picture"; spacing: DS.space.m
        Text { Layout.fillWidth: true; text: root.o.file || ""; font: DS.small; color: DS.ink2; elide: Text.ElideMiddle }
        DSButton { text: "Replace…"; kind: "outline"; onClicked: root.questions.picture(f => root.edit.replacePicture(f)) }
    }
    RowLayout { visible: root.o.kind === "picture" && root.o.missing === true; spacing: DS.space.s; Symbol { name: "exclamationmark.triangle"; size: 13; color: DS.warn } Text { text: "The file is missing"; font: DS.small; color: DS.warn } }

    // MARK: Shape
    Segments { visible: root.o.kind === "shape" && root.o.shape !== undefined; iconsOnly: true; items: [{ value: 0, title: "Rectangle", symbol: "rectangle" }, { value: 1, title: "Ellipse", symbol: "circle" }, { value: 2, title: "Rounded rectangle", symbol: "app" }]; value: root.o.shape; onPicked: v => root.set("shape", v) }
    Field {
        id: fill
        visible: root.o.kind !== "picture"; title: root.isDigits ? "Bar behind" : root.hasText ? "Bar behind the text" : "Fill"
        ColorWell { visible: root.o.fills === true; label: fill.title + " colour"; color: root.o.fillColor || "#ffffff"; onPicked: c => root.set("fillColor", c) }
        Toggle { Accessible.name: fill.title; checked: root.o.fills === true; onToggled: root.set("fills", checked) }
    }
    Field {
        visible: root.o.kind === "shape"; title: "Outline"
        NumberBox { visible: root.o.outline === true; implicitWidth: 52; Accessible.name: "Outline width"; from: 0; to: 200; decimals: 1; value: root.o.outlineWidth || 0; onChanged: v => root.set("outlineWidth", v) }
        ColorWell { visible: root.o.outline === true; label: "Outline colour"; color: root.o.outlineColor || "#ffffff"; onPicked: c => root.set("outlineColor", c) }
        Toggle { Accessible.name: "Outline"; checked: root.o.outline === true; onToggled: root.set("outline", checked) }
    }

    // MARK: Place
    SectionLabel { text: "Place"; Layout.topMargin: DS.space.m }
    RowLayout {
        spacing: DS.space.l
        Grid {
            Layout.alignment: Qt.AlignTop; columns: 3; spacing: 2
            Repeater {
                model: 9
                AbstractButton {
                    id: spot
                    required property int index
                    readonly property int column: index % 3
                    readonly property int line: Math.floor(index / 3)
                    readonly property string name: root.edit.placeTitle(column, line)
                    implicitWidth: 24; implicitHeight: 16
                    focusPolicy: Qt.TabFocus; Accessible.name: name
                    background: Rectangle { radius: 3; color: (root.o, root.edit.isAt(spot.column, spot.line)) ? DS.ink : spot.hovered ? DS.pressed : DS.raised; border.color: DS.line3; border.width: spot.visualFocus ? 1 : 0 }
                    onClicked: root.edit.place(column, line)
                    Tip { text: spot.name; shown: spot.hovered && !spot.down }
                }
            }
        }
        GridLayout {
            Layout.fillWidth: true; columns: 4; columnSpacing: DS.space.xs; rowSpacing: DS.space.s
            component Side: Text { font: DS.caption; color: DS.ink3; Layout.preferredWidth: 12 }
            component Number: NumberBox { Layout.fillWidth: true; implicitWidth: 44; from: -20000; to: 20000 }
            Side { text: "X" } Number { Accessible.name: "Left"; value: root.o.x || 0; onChanged: v => root.set("x", v) }
            Side { text: "Y" } Number { Accessible.name: "Top"; value: root.o.y || 0; onChanged: v => root.set("y", v) }
            Side { text: "W" } Number { Accessible.name: "Width"; from: 1; value: root.o.width || 0; onChanged: v => root.set("width", v) }
            Side { text: "H" } Number { Accessible.name: "Height"; from: 1; value: root.o.height || 0; onChanged: v => root.set("height", v) }
        }
    }
    Field { title: "Opacity"; SlimSlider { implicitWidth: 130; label: "Opacity"; value: root.o.opacity === undefined ? 1 : root.o.opacity; onMoved: root.set("opacity", value) } }
}
