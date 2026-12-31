import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design

AppWindow {
    id: root
    title: "Settings"
    width: 860; height: 600; minimumWidth: 720; minimumHeight: 440
    property var pages: App.ui.entries("settings")
    property string selected: App.ui.settingsPage || (pages.length ? pages[0].id : "")
    readonly property var current: { for (const p of pages) if (p.id === selected) return p; return pages.length ? pages[0] : null }
    Connections { target: App.ui; function onEntriesChanged() { root.pages = App.ui.entries("settings") } }
    RowLayout {
        anchors { fill: parent; margins: 8; topMargin: 40 }
        spacing: 8
        Panel {
            Layout.preferredWidth: 210; Layout.fillHeight: true
            ColumnLayout {
                anchors { fill: parent; margins: DS.space.m }
                spacing: 2
                Text { text: "Settings"; font: DS.display(17); color: DS.ink; Layout.leftMargin: DS.space.m; Layout.topMargin: DS.space.s; Layout.bottomMargin: DS.space.m }
                Repeater {
                    model: root.pages
                    ListRow { required property var modelData; selected: root.current && modelData.id === root.current.id; onClicked: root.selected = modelData.id; Symbol { name: parent.parent.modelData ? parent.parent.modelData.symbol : ""; size: 16 } Text { text: modelData.title; font: DS.body; color: parent.parent.inkColor || DS.ink2; Layout.fillWidth: true; elide: Text.ElideRight } }
                }
                Item { Layout.fillHeight: true }
            }
        }
        Panel {
            Layout.fillWidth: true; Layout.fillHeight: true
            EmptyState { visible: !root.current; anchors.fill: parent; symbol: "gearshape"; title: "No settings"; hint: "Modules add their pages here." }
            ScrollColumn {
                id: page
                visible: !!root.current
                anchors.fill: parent; inset: DS.space.xxl; spacing: DS.space.xl
                Text { text: root.current ? root.current.title : ""; font: DS.display(17); color: DS.ink }
                Loader { Layout.fillWidth: true; Layout.maximumWidth: 640; source: root.current ? root.current.view : "" }
            }
        }
    }
    Notice {}
}
