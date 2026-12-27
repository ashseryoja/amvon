import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render

/// Words of the selected objects. Letters selected while typing change alone, otherwise whole boxes do.
ColumnLayout {
    id: root
    required property var sheet
    readonly property var now: sheet.now
    spacing: DS.space.xl

    PropertyGroup {
        title: "Font"
        extra: [
            IconButton { symbol: "paintbrush"; label: "Copy style"; key: Fonts.main + "Shift+C"; size: 28; enabled: root.now.count === 1; onClicked: root.sheet.copyStyle() },
            IconButton { symbol: "paintbrush.fill"; label: "Paste style"; key: Fonts.main + "Shift+V"; size: 28; enabled: root.now.canPasteStyle === true; onClicked: root.sheet.pasteStyle() }
        ]
        FontPicker { sheet: root.sheet }
        Text { visible: root.now.fontMissing === true; Layout.fillWidth: true; text: "Not installed here. The name stays in the file."; font: DS.caption; color: DS.warn; wrapMode: Text.Wrap }
        FaceChoice { sheet: root.sheet }
        RowLayout {
            spacing: 2
            Flip { sheet: root.sheet; key: "bold"; symbol: "bold"; label: "Bold" }
            Flip { sheet: root.sheet; key: "italic"; symbol: "italic"; label: "Italic" }
            Flip { sheet: root.sheet; key: "underline"; symbol: "underline"; label: "Underline" }
            Flip { sheet: root.sheet; key: "strike"; symbol: "strikethrough"; label: "Strikethrough" }
            Item { Layout.fillWidth: true }
            IconButton { symbol: "textformat.size.smaller"; label: "Smaller text"; onClicked: root.sheet.resizeText(1 / 1.1) }
            IconButton { symbol: "textformat.size.larger"; label: "Bigger text"; onClicked: root.sheet.resizeText(1.1) }
        }
        CapitalsChoice { sheet: root.sheet }
        // Letters chosen while typing have a size of their own; the rest is about the whole box.
        NumberField { visible: root.now.isPart === true; sheet: root.sheet; key: "letterSize"; caption: "Size"; label: "Size of the chosen letters"; from: 1; to: 2000 }
        TextFitFields { visible: root.now.isPart !== true; Layout.fillWidth: true; fit: root.now.fit; onTaken: c => root.sheet.set("fit", c) }
        Check { visible: root.now.isPart !== true && !!root.now.fit && root.now.fit.known === true && root.now.fit.fills === false; sheet: root.sheet; key: "grows"; text: "Box grows with the text" }
    }
    PropertyGroup {
        title: "Letter colour"
        Segments { items: [{ value: "color", title: "Colour" }, { value: "gradient", title: "Gradient" }, { value: "cutOut", title: "Cut out" }]; value: root.now.letterFill === undefined ? "color" : root.now.letterFill; onPicked: v => root.sheet.set("letterFill", v) }
        ColorLine { visible: root.now.letterFill === undefined || root.now.letterFill === "color"; sheet: root.sheet; key: "letterColor"; label: "Text colour" }
        GradientEditor { visible: root.now.letterGradient !== undefined; sheet: root.sheet; key: "letterGradient" }
        Check { visible: root.now.letterGradient !== undefined; sheet: root.sheet; key: "gradientAcross"; text: "Across the whole slide" }
        Remark { visible: root.now.letterFill === "cutOut"; text: "Letters become holes." }
        Remark { visible: root.now.letterFill === "other"; text: "Filled with a picture or effect from another program. It is kept as it is." }
    }
    Hairline {}
    PropertyGroup {
        title: "Alignment"
        RowLayout {
            spacing: DS.space.s
            Segments { iconsOnly: true; inset: 6; items: [{ value: 0, title: "Left", symbol: "text.alignleft" }, { value: 2, title: "Centre", symbol: "text.aligncenter" }, { value: 1, title: "Right", symbol: "text.alignright" }, { value: 3, title: "Justified", symbol: "text.justify" }]; value: root.now.align; onPicked: v => root.sheet.set("align", v) }
            Item { Layout.fillWidth: true }
            Segments { iconsOnly: true; inset: 6; items: [{ value: 0, title: "Top", symbol: "align.vertical.top" }, { value: 1, title: "Middle", symbol: "align.vertical.center" }, { value: 2, title: "Bottom", symbol: "align.vertical.bottom" }]; value: root.now.valign; onPicked: v => root.sheet.set("valign", v) }
        }
    }
    Hairline {}
    LetterOutline { sheet: root.sheet; hasOnly: true }
    SwitchGroup { title: "Text shadow"; sheet: root.sheet; key: "textShadowOn"; ShadowEditor { sheet: root.sheet; key: "textShadow" } }
    Hairline {}
    ColumnLayout {
        spacing: DS.space.s
        MoreGroup {
            title: "Spacing and margins"; summary: root.now.spacingSummary || ""
            ColumnLayout {
                spacing: DS.space.xl
                PropertyGroup {
                    title: "Spacing"
                    Pairs {
                        NumberField { sheet: root.sheet; key: "lineHeight"; caption: "Lines"; label: "Line height"; unit: "×"; from: 0.2; to: 5; step: 0.05; decimals: 2 }
                        NumberField { sheet: root.sheet; key: "lineGap"; caption: "Gap"; label: "Extra space between lines"; from: 0; to: 500 }
                        NumberField { sheet: root.sheet; key: "kern"; caption: "Letters"; label: "Space between letters"; from: -100; to: 200 }
                        NumberField { sheet: root.sheet; key: "paragraphGap"; caption: "Paragraphs"; label: "Space after paragraphs"; from: 0; to: 500 }
                    }
                }
                PropertyGroup {
                    title: "Margins"
                    Pairs {
                        NumberField { sheet: root.sheet; key: "marginLeft"; caption: "Left"; label: "Left margin"; from: 0; to: 2000 }
                        NumberField { sheet: root.sheet; key: "marginRight"; caption: "Right"; label: "Right margin"; from: 0; to: 2000 }
                        NumberField { sheet: root.sheet; key: "marginTop"; caption: "Top"; label: "Top margin"; from: 0; to: 2000 }
                        NumberField { sheet: root.sheet; key: "marginBottom"; caption: "Bottom"; label: "Bottom margin"; from: 0; to: 2000 }
                    }
                }
            }
        }
        MoreGroup {
            title: "Lines"; summary: root.now.lineSummary || ""
            ColumnLayout {
                spacing: DS.space.l
                PropertyGroup {
                    title: "Line breaks"
                    Choice { label: "Line breaks"; sheet: root.sheet; key: "lineBreaks"; options: [[0, "Lines as typed"], [1, "One line"], [4, "Join lines with…"], [2, "One word per line"], [3, "One letter per line"]] }
                    TypedField { visible: root.now.lineBreaks === 4; label: "Between lines"; sheet: root.sheet; key: "lineDelimiter" }
                }
                SwitchGroup {
                    title: "Bar behind the lines"; sheet: root.sheet; key: "barOn"
                    RowLayout {
                        spacing: DS.space.s
                        ColorDot { label: "Bar colour"; sheet: root.sheet; key: "barColor" }
                        Choice { label: "Bar width"; sheet: root.sheet; key: "barStyle"; options: [[1, "As wide as each line"], [2, "As wide as the longest line"], [0, "As wide as the box"]] }
                    }
                    Pairs {
                        NumberField { sheet: root.sheet; key: "barWider"; caption: "Wider"; from: -1000; to: 1000 }
                        NumberField { sheet: root.sheet; key: "barTaller"; caption: "Taller"; from: -1000; to: 1000 }
                        NumberField { sheet: root.sheet; key: "barX"; caption: "Shift X"; from: -1000; to: 1000 }
                        NumberField { sheet: root.sheet; key: "barY"; caption: "Shift Y"; from: -1000; to: 1000 }
                    }
                }
                SwitchGroup {
                    id: marks
                    readonly property var list: root.now.list || ({ kind: -1, before: "", after: "", start: 1 })
                    title: "List"; isOn: root.now.list !== undefined; onSwitched: on => root.sheet.set("list", on)
                    Choice { label: "Marker"; value: marks.list.kind; options: ["Boxes", "Checks", "Circles", "Diamonds", "Dots", "Dashes", "Squares", "1  2  3", "a  b  c", "A  B  C", "i  ii  iii", "I  II  III"].map((t, i) => [i, t]); onPicked: v => root.sheet.set("list", { kind: v }) }
                    RowLayout {
                        visible: marks.list.kind > 6
                        spacing: DS.space.s
                        TypedField { Layout.preferredWidth: 10; label: "Before"; value: marks.list.before; onChanged: v => root.sheet.set("list", { before: v }) }
                        TypedField { Layout.preferredWidth: 10; label: "After"; value: marks.list.after; onChanged: v => root.sheet.set("list", { after: v }) }
                        NumberField { Layout.preferredWidth: 20; caption: "From"; label: "First number"; value: marks.list.start; from: 1; to: 9999; decimals: 0; onChanged: v => root.sheet.set("list", { start: v }) }
                    }
                }
            }
        }
        MoreGroup {
            title: "Scrolling"; summary: root.now.scrollSummary || ""
            SwitchGroup {
                title: "Scrolling"; sheet: root.sheet; key: "scrollOn"
                Choice { label: "Direction"; sheet: root.sheet; key: "scrollDirection"; options: [[0, "To the left"], [1, "To the right"], [2, "Up"], [3, "Down"]] }
                Field { title: "Speed"; SlimSlider { label: "Speed"; implicitWidth: 130; from: 0.05; to: 1; value: root.now.scrollRate || 0; onMoved: root.sheet.set("scrollRate", value) } }
                Check { sheet: root.sheet; key: "scrollRepeats"; text: "Repeat" }
                NumberField { visible: root.now.scrollRepeats === true; sheet: root.sheet; key: "scrollGap"; factor: 100; caption: "Gap between repeats"; unit: "%"; from: 0; to: 300; decimals: 0 }
                Check { sheet: root.sheet; key: "scrollOutside"; text: "Start outside the box" }
                RowLayout {
                    spacing: DS.space.s
                    NumberField { Layout.preferredWidth: 10; sheet: root.sheet; key: "scrollFadeIn"; factor: 100; caption: "Fade in"; unit: "%"; from: 0; to: 50; decimals: 0 }
                    NumberField { Layout.preferredWidth: 10; sheet: root.sheet; key: "scrollFadeOut"; factor: 100; caption: "Fade out"; unit: "%"; from: 0; to: 50; decimals: 0 }
                }
            }
        }
        MoreGroup { title: "Live text"; summary: root.now.linkSummary || ""; LiveTextFields { sheet: root.sheet } }
    }
}
