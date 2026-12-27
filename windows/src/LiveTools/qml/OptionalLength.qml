import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A switch with a length beside it: off, or after this long. `value` 0 means off.
RowLayout {
    id: root
    property string title
    property real value: 0
    property real suggested: 10
    property bool atOnce: false
    signal taken(real value)
    Layout.fillWidth: true
    Layout.minimumHeight: DS.height.control
    spacing: DS.space.m
    Toggle { Layout.fillWidth: true; text: root.title; checked: root.value > 0; onToggled: root.taken(checked ? root.suggested : 0) }
    LengthField { visible: root.value > 0; label: root.title + " after"; value: root.value; atOnce: root.atOnce; onTaken: v => root.taken(Math.max(1, v)) }
}
