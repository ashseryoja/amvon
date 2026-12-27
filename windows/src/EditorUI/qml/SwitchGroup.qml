import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Properties that can be switched off as a whole; the details show only when on.
ColumnLayout {
    id: root
    property string title
    property var sheet
    property string key
    property bool isOn: sheet ? sheet.now[key] === true : false
    default property alias content: inside.data
    signal switched(bool on)
    onSwitched: on => { if (sheet) sheet.set(key, on) }
    Layout.fillWidth: true
    spacing: DS.space.m
    Toggle { Layout.fillWidth: true; text: root.title; checked: root.isOn; onToggled: root.switched(checked) }
    ColumnLayout { id: inside; visible: root.isOn; Layout.fillWidth: true; spacing: DS.space.m }
}
