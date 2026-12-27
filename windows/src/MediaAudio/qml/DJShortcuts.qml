import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// Every shortcut of the panel in one place.
Popover {
    id: root
    padding: DS.space.l
    width: 340
    contentItem: ColumnLayout {
        spacing: DS.space.s
        Text { text: "Shortcuts"; font: DS.title; color: DS.ink; Layout.bottomMargin: DS.space.xs }
        Flickable {
            id: flick
            Layout.fillWidth: true; implicitHeight: Math.min(420, column.implicitHeight)
            contentHeight: column.implicitHeight; clip: true; boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: flick }
            ColumnLayout {
                id: column
                width: flick.width
                spacing: DS.space.s
                Repeater {
                    model: root.visible ? Media.dj.shortcuts : []
                    ColumnLayout {
                        id: row
                        required property var modelData
                        required property int index
                        spacing: DS.space.s
                        Hairline { visible: row.modelData.isAction && row.index > 0 && !Media.dj.shortcuts[row.index - 1].isAction; Layout.topMargin: DS.space.xs; Layout.bottomMargin: DS.space.xs }
                        Field { title: row.modelData.title; ShortcutBox { value: row.modelData.value; user: s => Media.dj.user(s, row.modelData.id); onRecorded: s => Media.dj.setShortcut(row.modelData.id, s) } }
                    }
                }
            }
        }
    }
}
