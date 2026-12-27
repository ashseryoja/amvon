import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A transition and its length. `inherits`: the words for taking the one from above, where there is one.
RowLayout {
    id: root
    property var sheet
    property string key
    property string inherits
    readonly property var transition: sheet.now[key] || { kind: 0, duration: 0, title: "", inherited: false }
    readonly property bool isOwn: !inherits || !transition.inherited
    Layout.fillWidth: true
    spacing: DS.space.s
    MenuField {
        label: "Transition"
        text: root.isOwn ? root.transition.title : root.inherits
        items: () => (root.inherits ? [{ id: "inherit", title: root.inherits, checked: !root.isOwn }, { line: true }] : []).concat(root.sheet.menu("transitions").map(t => ({ id: t.value, title: t.title, checked: root.isOwn && t.value === root.transition.kind })))
        onChosen: id => root.sheet.set(root.key, id === "inherit" ? { inherit: true } : { kind: Number(id) })
    }
    NumberField { visible: root.isOwn && root.transition.kind !== 0; Layout.fillWidth: false; Layout.preferredWidth: 76; label: "Duration"; value: root.transition.duration; unit: "s"; from: 0.05; to: 60; step: 0.1; decimals: 2; onChanged: v => root.sheet.set(root.key, { duration: v }) }
}
