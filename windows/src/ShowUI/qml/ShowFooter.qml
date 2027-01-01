import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render
import Amvon.ShowUI

/// Adding, transition, auto-advance, and what is being typed.
Item {
    id: root
    implicitHeight: 42
    /// With little room, what is always there gives way to what goes on now.
    readonly property bool isNarrow: width < 640
    readonly property bool isTyping: Show.typed !== ""
    readonly property bool counts: Show.clock.isRunning || Show.clock.isPaused
    readonly property bool tellsChosen: !isTyping && Show.selection.count > 1 && !(isNarrow && counts)
    RowLayout {
        anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.l }
        spacing: DS.space.m
        IconButton { symbol: "plus"; label: "Add slide"; onClicked: Show.order.addSlide() }
        TransitionFields { look: "pill"; symbol: "square.on.square.dashed"; label: "Transition between slides"; value: Show.options.transition; onTaken: v => Show.options.transition = v }
        ShowChoice { symbol: "forward.end"; text: root.isNarrow && (root.isTyping || root.counts || root.tellsChosen) ? "" : Show.changes.advance; name: "advance"; label: "Auto-advance"; Accessible.description: Show.changes.advance }
        RowLayout {
            visible: root.counts && !(root.isNarrow && root.isTyping)
            Layout.fillWidth: false
            spacing: DS.space.m
            Text { visible: Show.clock.isRunning; text: Show.clock.left + " s"; font.family: DS.small.family; font.pixelSize: DS.small.pixelSize; font.features: { "tnum": 1 } color: DS.ink2; Accessible.name: "Next slide in " + text }
            IconButton { visible: Show.clock.isRunning; symbol: "pause"; label: "Pause auto-advance"; onClicked: Show.clock.isPaused = true }
            DSButton { visible: !Show.clock.isRunning && !root.isNarrow; kind: "outline"; text: "Resume auto-advance"; onClicked: Show.clock.isPaused = false }
            IconButton { visible: !Show.clock.isRunning && root.isNarrow; symbol: "play"; label: "Resume auto-advance"; onClicked: Show.clock.isPaused = false }
        }
        Item { Layout.fillWidth: true }
        RowLayout {
            visible: root.isTyping
            Layout.fillWidth: false
            spacing: DS.space.s
            Text { text: "Slide"; font: DS.small; color: DS.ink3 }
            Text { text: Show.typed; font: DS.digits(18); color: DS.ink }
            Symbol { name: "return"; size: 13; color: DS.ink3 }
        }
        Text { visible: root.tellsChosen; text: Show.selection.count + " selected"; font: DS.small; color: DS.ink3 }
    }
}
