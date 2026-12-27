import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render
import Amvon.Interchange

/// How verses look: the verse and the reference apart from each other. Every change is kept at once.
Modal {
    id: root
    property size room
    readonly property var look: Bible.look
    onClosed: { Bible.editsLook = false; look.trial = 0; if (Bible.entry >= 0) Bible.focusField(Bible.entry) }
    onOpened: look.sortFonts()
    width: Math.min(1480, Math.max(880, room.width - 48)); height: Math.min(940, Math.max(560, room.height - 24))
    margins: 12
    readonly property var s: look.style
    // Nothing of this is worked out while the window is closed.
    Loader { anchors.fill: parent; active: root.visible; sourceComponent: all }
    Component {
    id: all
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 60; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl
            spacing: DS.space.l
            Text { text: "Bible look"; font: DS.display(17); color: DS.ink; Accessible.role: Accessible.Heading }
            Segments { items: [{ value: false, title: "Style of the screen" }, { value: true, title: "Own look" }]; value: root.look.own; onPicked: v => root.look.own = v }
            Item { Layout.fillWidth: true }
            MoreMenu {
                menu: DSMenu {
                    DSMenuItem { visible: root.look.canEdit; height: visible ? implicitHeight : 0; enabled: root.look.own; text: "Open in slide editor…"; onTriggered: root.look.openEditor() }
                    DSMenuSeparator { visible: root.look.canEdit; height: visible ? implicitHeight : 0 }
                    DSMenuItem { enabled: root.look.own; text: "Start over"; onTriggered: root.look.startOver() }
                }
            }
            DSButton { text: "Done"; kind: "primary"; tip: "Changes are kept as you make them"; key: "Esc"; onClicked: root.close() }
        }
        Hairline {}
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: DS.space.xl
                spacing: DS.space.l
                Item {
                    id: area
                    Layout.fillWidth: true; Layout.fillHeight: true
                    readonly property real aspect: root.look.canvas.width / Math.max(1, root.look.canvas.height)
                    Loader { anchors.centerIn: parent; width: Math.floor(Math.min(parent.width, parent.height * area.aspect)); height: Math.floor(width / area.aspect); sourceComponent: root.look.own ? canvas : picture }
                    Component { id: canvas; LookCanvas {} }
                    Component { id: picture; Card { Rectangle { anchors.fill: parent; radius: DS.radius.m; color: DS.bg } SlideThumbnail { anchors.fill: parent; slide: root.look.sample; radius: DS.radius.m; Accessible.role: Accessible.Graphic; Accessible.name: "How the verse will look" } } }
                }
                RowLayout {
                    Layout.fillWidth: true; spacing: DS.space.m
                    Segments { items: [{ value: 0, title: "Chosen verse" }, { value: 1, title: "Shortest" }, { value: 2, title: "Longest" }]; value: root.look.trial; onPicked: v => root.look.trial = v; HoverHandler { id: overTrial } Tip { text: "The verse the look is tried on, from the open chapter"; shown: overTrial.hovered } }
                    Text { Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); text: root.look.sampleTitle; font: DS.body; color: DS.ink2; elide: Text.ElideRight }
                    Text { visible: root.look.sampleParts > 1; text: "takes " + root.look.sampleParts + " slides"; font: DS.body; color: DS.ink3 }
                    Item { Layout.fillWidth: true }
                    RowLayout { visible: root.look.live; spacing: 6; AirDot {} Text { text: "On the screen, changes show at once"; font: DS.small; color: DS.ink3 } }
                }
            }
            Hairline { vertical: true }
            ScrollColumn {
                id: side
                Layout.preferredWidth: 319; Layout.maximumWidth: 319; Layout.fillHeight: true
                spacing: DS.space.m
                readonly property bool isVerse: root.look.part === 0
                readonly property bool styled: root.look.own && (isVerse || root.look.hasReference)
                component Switch: Toggle { Layout.fillWidth: true; Layout.minimumHeight: DS.height.control }
                Text { visible: !root.look.own; Layout.fillWidth: true; text: "Verses look the way songs do on each screen. Choose “Own look” to style the verse and the reference apart from each other."; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
                Segments { visible: root.look.own; items: [{ value: 0, title: "Verse" }, { value: 1, title: "Reference" }]; value: root.look.part; onPicked: v => root.look.part = v }
                Switch { visible: root.look.own && !side.isVerse; text: "Show the reference"; checked: root.look.hasReference; onToggled: root.look.hasReference = checked }
                Switch { visible: root.look.own && !side.isVerse && root.look.hasReference; text: "Name of the translation"; checked: root.look.addsTranslation; onToggled: root.look.addsTranslation = checked }
                ColumnLayout {
                    visible: side.styled
                    Layout.fillWidth: true; spacing: DS.space.m
                    FontPick { Layout.fillWidth: true; family: root.s.family || ""; fitting: root.look.fittingFonts; others: root.look.otherFonts; onPicked: f => root.look.set("family", f) }
                    RowLayout {
                        Layout.fillWidth: true; spacing: DS.space.s
                        Segments { iconsOnly: true; items: [{ value: 0, title: "Left", symbol: "text.alignleft" }, { value: 1, title: "Centre", symbol: "text.aligncenter" }, { value: 2, title: "Right", symbol: "text.alignright" }]; value: root.s.alignment; onPicked: v => root.look.set("alignment", v) }
                        Item { Layout.fillWidth: true }
                        IconButton { symbol: "bold"; label: "Bold"; active: root.s.bold === true; onClicked: root.look.set("bold", !root.s.bold) }
                        IconButton { symbol: "italic"; label: "Italic"; active: root.s.italic === true; onClicked: root.look.set("italic", !root.s.italic) }
                        ColorWell { label: "Text colour"; color: root.s.color || "#ffffff"; onPicked: c => root.look.set("color", c) }
                    }
                    SectionLabel { text: "Size"; Layout.topMargin: DS.space.s }
                    LookSize { fit: root.look.fit; onTaken: c => root.look.setFit(c) }
                    Text { visible: side.isVerse && (root.look.fit.fills !== true || typeof root.look.fit.smallest === "number"); Layout.fillWidth: true; text: "A verse that does not fit goes on the next slide."; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
                    SectionLabel { text: "Style"; Layout.topMargin: DS.space.s }
                    Field {
                        visible: side.isVerse; title: "Line height"
                        SlimSlider { Layout.preferredWidth: 96; label: "Line height"; from: 0.6; to: 2; value: Math.min(2, Math.max(0.6, root.s.lines || 1)); onMoved: root.look.set("lines", Math.round(value * 20) / 20) }
                        NumberBox { implicitWidth: 52; horizontalAlignment: Text.AlignRight; Accessible.name: "Line height"; from: 0.2; to: 5; step: 0.05; decimals: 2; value: root.s.lines || 1; onChanged: v => root.look.set("lines", v) }
                    }
                    Switch { text: "Capitals"; checked: root.s.capitals === true; onToggled: root.look.set("capitals", checked) }
                    Switch { text: "Shadow"; checked: root.s.shadow === true; onToggled: root.look.set("shadow", checked) }
                    RowLayout {
                        Layout.fillWidth: true; spacing: DS.space.m
                        Switch { text: "Bar behind the text"; checked: root.s.bar === true; onToggled: root.look.set("bar", checked) }
                        ColorWell { visible: root.s.bar === true; label: "Colour of the bar"; color: root.s.barColor || "#000000"; onPicked: c => root.look.set("barColor", c) }
                    }
                    SectionLabel { text: "Place"; Layout.topMargin: DS.space.s }
                    Field { title: "In its box"; Segments { iconsOnly: true; items: [{ value: 0, title: "At the top", symbol: "align.vertical.top" }, { value: 1, title: "In the middle", symbol: "align.vertical.center" }, { value: 2, title: "At the bottom", symbol: "align.vertical.bottom" }]; value: root.s.vertical; onPicked: v => root.look.set("vertical", v) } }
                    RowLayout {
                        Layout.fillWidth: true; spacing: DS.space.s
                        component Side: ColumnLayout {
                            id: one
                            property string caption
                            property string name
                            property string label
                            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 2
                            Text { text: one.caption; font: DS.caption; color: DS.ink3; Accessible.ignored: true }
                            NumberBox { Layout.fillWidth: true; implicitWidth: 40; horizontalAlignment: Text.AlignRight; Accessible.name: one.label; from: -20000; to: 20000; value: root.s[one.name] || 0; onChanged: v => root.look.set(one.name, v); Tip { text: one.label; shown: parent.hovered && !parent.activeFocus } }
                        }
                        Side { caption: "X"; name: "x"; label: "Left" }
                        Side { caption: "Y"; name: "y"; label: "Top" }
                        Side { caption: "W"; name: "width"; label: "Width" }
                        Side { caption: "H"; name: "height"; label: "Height" }
                    }
                    Field {
                        title: "Both boxes"
                        DropMenu {
                            text: "Move to"; tip: "Moves the verse and the reference"
                            menu: DSMenu { DSMenuItem { text: "Whole screen"; onTriggered: root.look.arrange(0) } DSMenuItem { text: "Upper part"; onTriggered: root.look.arrange(1) } DSMenuItem { text: "Lower part"; onTriggered: root.look.arrange(2) } }
                        }
                    }
                }
            }
        }
    }
    }
}
