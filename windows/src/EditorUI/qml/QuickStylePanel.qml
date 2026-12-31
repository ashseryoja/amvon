import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render

/// The look of the words on many slides at once.
Item {
    id: root
    readonly property alias style: style
    readonly property var now: style.now
    implicitWidth: 302; implicitHeight: 620
    QuickStyle { id: style }
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        ColumnLayout {
            Layout.margins: DS.space.xl; spacing: DS.space.m
            Segments { visible: style.picked > 0; items: [{ value: false, title: style.picked === 1 ? "1 slide" : style.picked + " slides" }, { value: true, title: "Whole presentation" }]; value: style.whole; onPicked: v => style.whole = v }
            Text { visible: style.picked === 0; text: "Whole presentation"; font: DS.display(13); color: DS.ink }
            Card { visible: style.slide !== undefined; Layout.fillWidth: true; Layout.preferredHeight: Math.min(200, Math.round(width * style.ratio)); SlideThumbnail { anchors.fill: parent; radius: DS.radius.m; slide: style.slide } }
            RowLayout {
                visible: style.tight > 0; spacing: DS.space.s
                Symbol { name: "exclamationmark.triangle"; size: 13; color: DS.warn }
                Text { Layout.fillWidth: true; text: style.tight === 1 ? "Text does not fit on 1 slide" : "Text does not fit on " + style.tight + " slides"; font: DS.small; color: DS.warn; elide: Text.ElideRight }
            }
        }
        Hairline {}
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            Text { visible: !style.hasText; anchors.centerIn: parent; text: "There is no text on these slides."; font: DS.small; color: DS.ink3 }
            ScrollColumn {
                visible: style.hasText; anchors.fill: parent; spacing: DS.space.xl
                PropertyGroup {
                    title: "Text"
                    SheetChoice { visible: style.names.length > 1; label: "Text boxes"; value: style.box; items: [["", "Every text box"]].concat(style.names.map(n => [n, n])); onPicked: v => style.box = v }
                    SheetFont { sheet: style }
                    FaceChoice { sheet: style }
                    TextFitFields { Layout.fillWidth: true; fit: root.now.fit; onTaken: c => style.set("fit", c) }
                    RowLayout {
                        spacing: DS.space.s
                        SheetColor { label: "Text colour"; sheet: style; key: "letterColor" }
                        CapitalsChoice { sheet: style }
                    }
                    RowLayout {
                        spacing: DS.space.s
                        Segments { iconsOnly: true; items: [{ value: 0, title: "Left", symbol: "text.alignleft" }, { value: 2, title: "Centre", symbol: "text.aligncenter" }, { value: 1, title: "Right", symbol: "text.alignright" }]; value: root.now.align; onPicked: v => style.set("align", v) }
                        Item { Layout.fillWidth: true }
                        Segments { iconsOnly: true; items: [{ value: 0, title: "Top", symbol: "align.vertical.top" }, { value: 1, title: "Middle", symbol: "align.vertical.center" }, { value: 2, title: "Bottom", symbol: "align.vertical.bottom" }]; value: root.now.valign; onPicked: v => style.set("valign", v) }
                    }
                }
                Hairline {}
                LetterOutline { sheet: style }
                SwitchGroup { title: "Text shadow"; sheet: style; key: "textShadowOn"; ShadowEditor { sheet: style; key: "textShadow" } }
                Hairline {}
                PropertyGroup {
                    title: "Theme"
                    MenuButton {
                        id: theme
                        Layout.fillWidth: true
                        label: "Apply a theme"; text: "Apply a theme…"; isOpen: themes.visible; onOpening: themes.open()
                        SidePopover { id: themes; anchor: theme; contentItem: ThemeChoice { scopes: [style.whole ? "For the whole presentation" : "For the chosen slides"]; onApplied: slide => { themes.close(); style.applyTheme(slide) } onClosed: themes.close() } }
                    }
                }
            }
        }
    }
}
