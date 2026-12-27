import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

/// How something appears: a kind and its length. `value`: {kind, duration}.
RowLayout {
    id: root
    property var value: ({ kind: "cut", duration: 0 })
    signal taken(var value)
    Layout.fillWidth: true
    spacing: DS.space.m
    Select { Layout.fillWidth: true; Accessible.description: "Transition"; items: Tools.transitions(); value: root.value.kind; onPicked: v => root.taken({ kind: v, duration: root.value.duration }) }
    NumberBox { visible: root.value.kind !== "cut"; implicitWidth: 62; Accessible.name: "Seconds"; from: 0; to: 10; step: 0.1; decimals: 1; unit: "s"; value: root.value.duration; onChanged: v => root.taken({ kind: root.value.kind, duration: v }) }
}
