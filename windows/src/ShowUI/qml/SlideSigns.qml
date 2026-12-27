import QtQuick
import Amvon.Design

/// Small signs: what the slide starts, and what needs attention. Their explanations are shown by the board, one for all slides.
Row {
    id: root
    property var signs: []
    property Item board
    spacing: 5
    Repeater {
        model: root.signs
        Row {
            id: sign
            required property var modelData
            readonly property color ink: modelData.tone === "warn" ? DS.warn : modelData.tone === "ink4" ? DS.ink4 : DS.ink3
            spacing: 2
            Symbol { visible: !!sign.modelData.symbol; anchors.verticalCenter: parent.verticalCenter; name: sign.modelData.symbol || ""; size: 13; color: sign.ink }
            Text { visible: !!sign.modelData.words; anchors.verticalCenter: parent.verticalCenter; text: sign.modelData.words || ""; font: DS.caption; color: sign.ink }
            HoverHandler { enabled: !!sign.modelData.tip; onHoveredChanged: root.board.explain(sign, hovered ? sign.modelData.tip : "") }
        }
    }
}
