import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// Title, content, and the two ways out.
Modal {
    id: root
    property string heading
    property string button: "OK"
    property bool ready: true
    property bool cancels: true
    /// Nothing to fill in: the keyboard starts at the button.
    property bool confirms: false
    default property alias parts: inside.data
    signal accepted()
    width: 340
    onClosed: Show.questions.dismiss()
    contentItem: ColumnLayout {
        id: page
        spacing: DS.space.xl
        Keys.onReturnPressed: if (root.ready) root.accepted()
        Keys.onEnterPressed: if (root.ready) root.accepted()
        Text { Layout.fillWidth: true; Layout.topMargin: DS.space.xxl; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; text: root.heading; font: DS.display(15); color: DS.ink; wrapMode: Text.Wrap; Accessible.role: Accessible.Heading }
        ColumnLayout { id: inside; Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; spacing: DS.space.m }
        RowLayout {
            Layout.fillWidth: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; Layout.bottomMargin: DS.space.xxl; spacing: DS.space.m
            Item { Layout.fillWidth: true }
            DSButton { visible: root.cancels; text: "Cancel"; onClicked: root.close() }
            DSButton { text: root.button; kind: "primary"; enabled: root.ready; focus: root.confirms; onClicked: root.accepted() }
        }
    }
}
