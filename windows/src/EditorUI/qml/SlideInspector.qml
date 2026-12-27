import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// The slide itself: background, transition, theme, notes, size.
ColumnLayout {
    id: root
    required property var sheet
    readonly property var now: sheet.now
    readonly property bool isPresentation: now.isPresentation === true
    spacing: DS.space.xl

    ColumnLayout {
        spacing: DS.space.m
        SwitchGroup { title: "Background"; sheet: root.sheet; key: "backgroundOn"; ColorLine { sheet: root.sheet; key: "background"; label: "Background colour"; alpha: false } }
        DSButton { visible: root.isPresentation && root.now.slides > 1; kind: "outline"; text: "Use on all slides"; onClicked: root.sheet.set("backgroundEverywhere") }
    }
    Hairline { visible: root.isPresentation }
    PropertyGroup { visible: root.isPresentation; title: "Transition"; TransitionChoice { sheet: root.sheet; key: "transition"; inherits: "Same as presentation" } }
    PropertyGroup {
        visible: root.isPresentation; title: "Theme"
        FieldFace {
            id: theme
            label: "Apply a theme"; text: "Apply a theme…"; isOpen: themes.visible; onClicked: themes.open()
            SidePopover { id: themes; anchor: theme; contentItem: ThemeChoice { onApplied: (slide, everywhere) => { themes.close(); root.sheet.applyTheme(slide, everywhere) } onClosed: themes.close() } }
        }
    }
    PropertyGroup { visible: root.isPresentation; title: "Notes"; NotesField { sheet: root.sheet } }
    Hairline {}
    ColumnLayout {
        spacing: DS.space.s
        MoreGroup {
            title: root.isPresentation ? "Size of all slides" : "Slide size"; summary: root.now.sizeTitle || ""
            ColumnLayout {
                spacing: DS.space.m
                MenuField { label: "Size presets"; text: root.now.isOwnSize ? "Own size" : root.now.sizeTitle || ""; items: () => root.sheet.menu("sizes"); onChosen: id => root.sheet.set("size", Number(id)) }
                RowLayout {
                    spacing: DS.space.s
                    NumberField { Layout.preferredWidth: 10; sheet: root.sheet; key: "width"; caption: "W"; label: "Slide width"; from: 16; to: 16384; decimals: 0 }
                    NumberField { Layout.preferredWidth: 10; sheet: root.sheet; key: "height"; caption: "H"; label: "Slide height"; from: 16; to: 16384; decimals: 0 }
                }
                Check { sheet: root.sheet; key: "scales"; text: "Scale objects with it" }
            }
        }
        MoreGroup {
            visible: root.isPresentation
            title: "Default transition"; summary: root.now.defaultTransition === undefined || root.now.defaultTransition.inherited ? "Same as output" : root.now.defaultTransition.title
            TransitionChoice { sheet: root.sheet; key: "defaultTransition"; inherits: "Same as output" }
        }
    }
}
