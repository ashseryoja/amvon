import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Asks for one name. `ask("Old name")`, `onNamed: name => …`
Modal {
    id: root
    property string heading
    property string button: "Rename"
    signal named(string name)
    function ask(now) { field.text = now; open(); field.forceActiveFocus(); field.selectAll() }
    function done() { close(); named(field.text) }
    width: 320
    contentItem: ColumnLayout {
        spacing: DS.space.xl
        Text { Layout.fillWidth: true; Layout.topMargin: DS.space.xxl; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; text: root.heading; font: DS.display(15); color: DS.ink; wrapMode: Text.Wrap; Accessible.role: Accessible.Heading }
        TextBox { id: field; Layout.fillWidth: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; placeholderText: "Name"; Accessible.name: "Name"; onAccepted: root.done() }
        RowLayout {
            Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; Layout.bottomMargin: DS.space.xxl; spacing: DS.space.m
            Item { Layout.fillWidth: true }
            DSButton { text: "Cancel"; onClicked: root.close() }
            DSButton { kind: "primary"; text: root.button; onClicked: root.done() }
        }
    }
}
