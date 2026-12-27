import QtQuick
import Amvon.Core
import Amvon.Design

/// In the bar of Show while a presentation with slides is open.
IconButton {
    id: root
    readonly property bool useful: App.ui.mode === "show" && watch.hasSlides
    visible: useful
    symbol: "textformat.alt"; label: "Quick text style"
    active: pop.visible
    onClicked: pop.open()
    onUsefulChanged: if (!useful) pop.close()
    OpenPresentation { id: watch; onReplaced: pop.close() }
    // Made anew each time it opens, for the slides chosen then.
    Popover { id: pop; padding: 0; contentItem: Loader { active: pop.visible; width: 302; height: 620; sourceComponent: QuickStylePanel {} } }
}
