import QtQuick.Layouts
import Amvon.Design

SwitchGroup {
    id: root
    /// Offers to leave the inside of the letters empty.
    property bool hasOnly: false
    title: "Letter outline"; key: "letterOutline"
    RowLayout {
        spacing: DS.space.s
        SheetColor { label: "Outline colour"; sheet: root.sheet; key: "letterOutlineColor" }
        NumberField { sheet: root.sheet; key: "letterOutlineWidth"; caption: "Thickness"; unit: "%"; from: 0.1; to: 50; step: 0.5 }
    }
    Check { visible: root.hasOnly; sheet: root.sheet; key: "letterOutlineOnly"; text: "Outline only" }
}
