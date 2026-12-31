import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools
import Amvon.Render

/// How timers look on the screen: a picture of it, and everything that can be changed. A timer on the screen follows at once.
ColumnLayout {
    id: root
    spacing: 0
    SlideEdit { id: look; isLook: true }
    StyleEdit { id: style }
    Shortcut { sequences: ["Escape"]; onActivated: Tools.isEditingLook = false }
    PanelHeader {
        title: "Timer look"
        IconButton {
            id: more
            symbol: "ellipsis"; label: "More for the look"; onClicked: menu.popup(more, 0, more.height + 4)
            DSMenu {
                id: menu
                DSMenuItem { text: "Open in slide editor"; symbol: "square.and.pencil"; enabled: Tools.hasSlideEditor; onTriggered: look.openInEditor() }
                DSMenuItem { text: "Start over"; symbol: "arrow.counterclockwise"; enabled: !look.isStandard; onTriggered: look.startOver() }
            }
        }
        DSButton { Layout.leftMargin: DS.space.s; text: "Done"; kind: "primary"; onClicked: Tools.isEditingLook = false }
    }
    ScrollColumn {
        Layout.fillWidth: true; Layout.fillHeight: true
        spacing: DS.space.m; inset: DS.space.l
        SlideCanvas { edit: look; Layout.fillWidth: true; Layout.topMargin: DS.space.s - DS.space.l; Layout.bottomMargin: DS.space.s }
        ElementFields { visible: look.index >= 0; edit: look }
        SectionLabel { text: "Time"; Layout.topMargin: DS.space.m }
        TimerStyleFields { edit: style; isNarrow: true }
        SectionLabel { text: "Screen"; Layout.topMargin: DS.space.m }
        Field {
            title: "Cover the slides"
            ColorWell { visible: look.covers; label: "Background colour"; color: look.background; onPicked: c => look.background = c }
            Toggle { Accessible.name: "Cover the slides"; checked: look.covers; onToggled: look.covers = checked }
        }
        SectionLabel { text: "Appears with" }
        TransitionFields { Layout.fillWidth: true; value: look.transition; onTaken: v => look.transition = v }
    }
}
