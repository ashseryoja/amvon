import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Interchange

/// A field whose keys lead on: Tab, Return and the arrows are answered by the Bible page, not by the window.
ColumnLayout {
    id: root
    required property int entry
    required property string name
    property string tip: name
    property alias placeholder: field.placeholderText
    property real size: 16
    spacing: DS.space.xs
    Text { Layout.leftMargin: DS.space.xs; text: root.name; font: DS.caption; color: DS.ink3; Accessible.ignored: true }
    TextBox {
        id: field
        Layout.fillWidth: true; Layout.preferredHeight: 36
        font: DS.text(root.size)
        Accessible.name: root.name
        background: Rectangle { radius: DS.radius.s; color: DS.well; border.color: Bible.fields.troubleEntry === root.entry ? DS.warn : Bible.fields.entry === root.entry ? DS.line3 : DS.line }
        Component.onCompleted: Bible.fields.attach(field, root.entry)
        onTextEdited: Bible.fields.typed(text, root.entry)
        onActiveFocusChanged: if (activeFocus) Bible.fields.entered(root.entry)
        Keys.onPressed: e => e.accepted = Bible.fields.press(e.key, e.modifiers, root.entry)
        Tip { text: root.tip; shown: field.hovered && !field.activeFocus }
    }
}
