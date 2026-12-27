import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render

/// Slides that are cut off in a common style, as they would look.
ListView {
    id: root
    implicitWidth: 420; implicitHeight: Math.min(420, count * 86 + 24)
    clip: true; boundsBehavior: Flickable.StopAtBounds
    topMargin: DS.space.l; bottomMargin: DS.space.l; spacing: DS.space.m
    ScrollBar.vertical: SlimScrollBar {}
    WheelScroll { flickable: root }
    delegate: RowLayout {
        id: line
        required property var modelData
        x: DS.space.l; width: ListView.view.width - 2 * DS.space.l; height: 78
        spacing: DS.space.l
        Rectangle {
            implicitWidth: 130; implicitHeight: 73; radius: DS.radius.s; color: DS.bg
            SlideThumbnail { anchors.fill: parent; radius: DS.radius.s; slide: line.modelData.slide }
            Rectangle { anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: DS.line }
        }
        ColumnLayout {
            Layout.fillWidth: true; spacing: 2
            Text { Layout.fillWidth: true; text: line.modelData.title; font: DS.strong; color: DS.ink; elide: Text.ElideRight }
            Text { Layout.fillWidth: true; text: line.modelData.words; font: DS.small; color: DS.ink3; elide: Text.ElideRight; wrapMode: Text.Wrap; maximumLineCount: 2 }
            Text { Layout.fillWidth: true; text: line.modelData.detail; font: DS.caption; color: DS.ink4; elide: Text.ElideRight }
        }
    }
}
