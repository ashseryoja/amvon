import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// The small panel over the slides in which the words of one slide are fixed. `QuickEdit` opens it and says where.
Popup {
    id: root
    property var editor
    property string title
    property real slideWidth: 480
    property real slideHeight: 270
    readonly property alias surface: words
    signal closeWanted()
    /// All of it stays within the window, also when that gets smaller.
    function place(nx, ny) { x = Math.max(0, Math.min(parent.width - width, nx)); y = Math.max(0, Math.min(parent.height - height, ny)) }
    width: slideWidth + 16; height: slideHeight + 46
    padding: 0; modal: false; focus: true
    // It stays while other slides are clicked and shown.
    closePolicy: Popup.NoAutoClose
    background: Item {
        Rectangle { anchors.fill: parent; radius: DS.radius.l; color: DS.bg }
        Panel { anchors.fill: parent }
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: DS.quick } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: DS.quick } }
    Connections { target: root.parent; function onWidthChanged() { root.place(root.x, root.y) } function onHeightChanged() { root.place(root.x, root.y) } }
    contentItem: Item {
        Accessible.role: Accessible.Dialog; Accessible.name: "Quick edit"
        Item {
            id: bar
            width: parent.width; height: 38
            DragHandler {
                target: null; cursorShape: active ? Qt.ClosedHandCursor : undefined
                property point from
                onActiveChanged: if (active) from = Qt.point(root.x, root.y)
                onActiveTranslationChanged: if (active) root.place(from.x + moved.x, from.y + moved.y)
                readonly property point moved: Qt.point(centroid.scenePosition.x - centroid.scenePressPosition.x, centroid.scenePosition.y - centroid.scenePressPosition.y)
            }
            RowLayout {
                anchors { fill: parent; leftMargin: DS.space.s; rightMargin: DS.space.xl } spacing: DS.space.s
                IconButton { symbol: "xmark"; label: "Close and keep the changes"; key: "Esc"; onClicked: root.closeWanted() }
                Text { Layout.fillWidth: true; text: root.title; font: DS.small; color: DS.ink2; elide: Text.ElideRight }
            }
        }
        SlideWords {
            id: words
            x: 8; y: 38; width: root.slideWidth; height: root.slideHeight
            focus: true
            design: DS; editor: root.editor; radius: DS.radius.s
            Accessible.role: Accessible.Grouping; Accessible.name: "Words of the slide"
            onEscaped: root.closeWanted()
            onMenuWanted: menu.popup()
            TextMenu { id: menu; field: words }
        }
        Rectangle { anchors.fill: words; color: "transparent"; border.color: DS.line2; radius: DS.radius.s }
    }
}
