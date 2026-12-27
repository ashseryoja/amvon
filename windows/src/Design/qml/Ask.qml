import QtQuick
import QtQuick.Layouts

/// A question before something that cannot be undone. `Ask { id: ask }` … `ask.ask("Delete “Song”?", "The file goes to the Recycle Bin.", "Delete", () => model.remove())`
Modal {
    id: root
    property string question
    property string detail
    property string action: "Delete"
    property bool danger: true
    property var then
    function ask(q, d, a, f, dangerous) { question = q; detail = d; action = a; then = f; danger = dangerous !== false; open() }
    width: 380
    ColumnLayout {
        width: parent.width
        spacing: DS.space.m
        Text { Layout.fillWidth: true; Layout.topMargin: DS.space.xxl; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; text: root.question; font: DS.display(14); color: DS.ink; wrapMode: Text.Wrap }
        Text { visible: text !== ""; Layout.fillWidth: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; text: root.detail; font: DS.body; color: DS.ink3; wrapMode: Text.Wrap }
    }
    footer: [
        DSButton { text: root.action; kind: root.danger ? "danger" : "primary"; focus: true; onClicked: { const f = root.then; root.close(); if (f) f() } },
        DSButton { text: "Cancel"; kind: "outline"; onClicked: root.close() }
    ]
}
