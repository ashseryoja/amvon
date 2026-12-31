import QtQuick

/// Asks for a name. `NameAsk { id: names }` … `names.ask("Name of the playlist", "Songs", "Rename", name => …)`
Modal {
    id: root
    property string action: "Save"
    /// An empty name takes the name away.
    property bool allowsEmpty: false
    readonly property bool isFine: allowsEmpty || field.text.trim() !== ""
    property var then
    function ask(question, value, a, f) { title = question; field.text = value || ""; action = a || "Save"; then = f; open(); field.forceActiveFocus(); field.selectAll() }
    function finish() { if (!isFine) return; const name = field.text.trim(), f = then; close(); if (f) f(name) }
    width: 340
    TextBox { id: field; x: DS.space.xxl; width: root.width - 2 * DS.space.xxl; placeholderText: "Name"; Accessible.name: "Name"; Accessible.description: root.title; onAccepted: root.finish() }
    footer: [
        DSButton { text: root.action; kind: "primary"; enabled: root.isFine; onClicked: root.finish() },
        DSButton { text: "Cancel"; kind: "outline"; onClicked: root.close() }
    ]
}
