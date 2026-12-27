import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Asks for a name. `ask("New collection", "Create", "", name => …)`
Modal {
    id: root
    property string action
    property var then
    function ask(q, a, value, f) { title = q; action = a; then = f; field.text = value; open(); field.forceActiveFocus(); field.selectAll() }
    function done() { const name = field.text.trim(), f = then; if (name === "") return; close(); if (f) f(name) }
    width: 340
    TextBox { id: field; x: DS.space.xxl; width: root.width - 2 * DS.space.xxl; placeholderText: "Name"; onAccepted: root.done() }
    footer: [
        DSButton { text: root.action; kind: "primary"; enabled: field.text.trim() !== ""; onClicked: root.done() },
        DSButton { text: "Cancel"; onClicked: root.close() }
    ]
}
