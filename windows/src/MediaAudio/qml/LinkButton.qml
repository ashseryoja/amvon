import QtQuick
import QtQuick.Templates as T
import Amvon.Design

/// Underlined words that do something, inside a line of text.
T.AbstractButton {
    id: root
    property color color: DS.ink
    property bool underlined: true
    property string tip
    implicitWidth: words.implicitWidth; implicitHeight: Math.max(18, words.implicitHeight)
    font: DS.small
    focusPolicy: Qt.TabFocus
    Accessible.name: text
    contentItem: Text { id: words; text: root.text; font.family: root.font.family; font.pixelSize: root.font.pixelSize; font.underline: root.underlined || root.visualFocus; color: root.hovered ? DS.ink : root.color; verticalAlignment: Text.AlignVCenter }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    Tip { text: root.tip; shown: root.hovered && !root.down }
}
