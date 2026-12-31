import QtQuick

/// A name that is taken over when typing ends; an empty one is refused unless it means something. `NameBox { name: model.name; onRenamed: t => model.name = t }`
TextBox {
    id: root
    property string name
    property string label: "Name"
    property bool allowsEmpty: false
    signal renamed(string name)
    function finish() { focus = false }
    implicitWidth: 220
    Accessible.name: label
    Binding { target: root; property: "text"; value: root.name; when: !root.activeFocus; restoreMode: Binding.RestoreNone }
    onNameChanged: text = name
    onEditingFinished: { const n = text.trim(); if (n === "" && !allowsEmpty) text = name; else if (n !== name) renamed(n) }
    onAccepted: finish()
    Keys.onEscapePressed: { text = name; finish() }
    ClickAway { item: root; active: root.activeFocus; onAway: root.finish() }
}
