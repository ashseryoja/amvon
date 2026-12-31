import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// Adding, transition, auto-advance, and what is being typed.
Item {
    implicitHeight: 42
    RowLayout {
        anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.l }
        spacing: DS.space.m
        IconButton { symbol: "plus"; label: "Add slide"; onClicked: Show.addSlideAtEnd() }
        ShowChoice { symbol: "square.on.square.dashed"; text: Show.transition; name: "transition"; label: "Transition between slides" }
        ShowChoice { symbol: "forward.end"; text: Show.advance; name: "advance"; label: "Auto-advance" }
        Text { visible: Show.clock.isRunning; text: Show.clock.left + " s"; font.family: DS.small.family; font.pixelSize: DS.small.pixelSize; font.features: { "tnum": 1 } color: DS.ink2; Accessible.name: "Next slide in " + text }
        IconButton { visible: Show.clock.isRunning; symbol: "pause"; label: "Pause auto-advance"; onClicked: Show.clock.isPaused = true }
        DSButton { visible: !Show.clock.isRunning && Show.clock.isPaused; kind: "outline"; text: "Resume auto-advance"; onClicked: Show.clock.isPaused = false }
        Item { Layout.fillWidth: true }
        RowLayout {
            visible: Show.typed !== ""
            spacing: DS.space.s
            Text { text: "Slide"; font: DS.small; color: DS.ink3 }
            Text { text: Show.typed; font: DS.digits(18); color: DS.ink }
            Symbol { name: "return"; size: 13; color: DS.ink3 }
        }
        Text { visible: Show.typed === "" && Show.selectionCount > 1; text: Show.selectionCount + " selected"; font: DS.small; color: DS.ink3 }
    }
}
