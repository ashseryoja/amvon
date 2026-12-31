import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

/// A window within the window, over a dimmed page. `title` at the top, `footer` for its buttons.
Popup {
    id: root
    property string title
    property alias footer: buttons.data
    /// The buttons take the whole width, with an `Item { Layout.fillWidth: true }` somewhere between them.
    property bool spreads: false
    default property alias content: body.data
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true; focus: true
    padding: 0
    margins: 20
    closePolicy: Popup.CloseOnEscape
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.6) }
    background: Panel { radius: DS.radius.xl; Rectangle { anchors.fill: parent; radius: DS.radius.xl; color: DS.white(0.02) } }
    contentItem: ColumnLayout {
        spacing: 0
        RowLayout {
            visible: root.title !== ""
            Layout.fillWidth: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.l; Layout.preferredHeight: 52
            Text { text: root.title; font: DS.display(15); color: DS.ink; Layout.fillWidth: true; elide: Text.ElideRight }
            IconButton { symbol: "xmark"; label: "Close"; onClicked: root.close() }
        }
        Item { id: body; Layout.fillWidth: true; Layout.fillHeight: true; implicitHeight: childrenRect.height; implicitWidth: childrenRect.width }
        RowLayout { id: buttons; visible: children.length > 0; Layout.fillWidth: spreads; Layout.alignment: Qt.AlignRight; Layout.margins: DS.space.xl; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; spacing: DS.space.m; layoutDirection: Qt.RightToLeft }
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: DS.quick } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: DS.quick } }
}
