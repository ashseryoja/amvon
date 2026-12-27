import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Helpers of the canvas, the same for all slides, and the guides of this one.
ColumnLayout {
    id: root
    required property var tools
    readonly property var o: CanvasOptions
    spacing: DS.space.m
    component Row: Toggle { Layout.fillWidth: true; Layout.minimumWidth: 236 }
    Row { id: snap; text: "Snap into place"; checked: root.o.snaps; onToggled: root.o.snaps = checked; Tip { text: "Hold " + (Fonts.main === "Ctrl+" ? "Ctrl" : Fonts.main) + " while dragging to move freely"; shown: snap.hovered } }
    Row { text: "Rulers"; checked: root.o.showsRulers; onToggled: root.o.showsRulers = checked }
    Row { text: "Guides"; checked: root.o.showsGuides; onToggled: root.o.showsGuides = checked }
    Row { text: "Safe area"; checked: root.o.showsSafeArea; onToggled: root.o.showsSafeArea = checked }
    Row { text: "Grid"; checked: root.o.showsGrid; onToggled: root.o.showsGrid = checked }
    NumberField { visible: root.o.showsGrid; caption: "Grid step"; value: root.o.gridStep; from: 2; to: 500; decimals: 0; onChanged: v => root.o.gridStep = v }
    ColumnLayout {
        visible: root.o.showsGuides
        spacing: DS.space.m
        Hairline {}
        DSButton { kind: "outline"; text: "Add guides at the middle"; onClicked: root.tools.addGuides() }
        RowLayout {
            visible: root.tools.hasGuides
            spacing: DS.space.s
            DSButton { text: "Remove guides"; onClicked: root.tools.removeGuides() }
            DSButton { visible: root.tools.hasOthers; text: "Use on all slides"; onClicked: root.tools.useGuidesEverywhere() }
        }
        Text { text: "Drag from a ruler to add a guide."; font: DS.caption; color: DS.ink3 }
    }
}
