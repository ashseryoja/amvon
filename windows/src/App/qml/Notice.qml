import QtQuick
import QtQuick.Controls.Basic
import Amvon.Core
import Amvon.Design

/// The message for the operator at the foot of a window, with a way out where there is one. It lies over everything, also over a dimmed page, takes no keys and moves nothing.
Popup {
    id: root
    readonly property var now: App.ui.notices.current
    /// Stays while the strip fades.
    property var shown: ({})
    onNowChanged: if (now.text !== undefined) shown = now
    Component.onCompleted: if (now.text !== undefined) shown = now
    parent: Overlay.overlay; z: 100
    x: parent ? Math.round((parent.width - width) / 2) : 0; y: parent ? parent.height - height - DS.space.xxl : 0
    visible: now.text !== undefined
    modal: false; focus: false; closePolicy: Popup.NoAutoClose; padding: 0
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: DS.base } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: DS.base } }
    background: Rectangle { radius: 20; color: DS.popup; border.color: DS.line2 }
    contentItem: Item {
        implicitWidth: row.implicitWidth + DS.space.l + DS.space.s; implicitHeight: Math.max(40, row.implicitHeight + 2 * DS.space.s)
        Accessible.role: Accessible.AlertMessage; Accessible.name: root.shown.text || ""
        Row {
            id: row
            x: DS.space.l; anchors.verticalCenter: parent.verticalCenter
            spacing: DS.space.m
            readonly property real room: (root.parent ? root.parent.width : 600) - 140 - (offer.visible ? offer.width + DS.space.m : 0) - (root.shown.isError ? 28 : 0)
            Symbol { visible: !!root.shown.isError; anchors.verticalCenter: parent.verticalCenter; name: "exclamationmark.triangle"; color: DS.warn; size: 16 }
            Text { anchors.verticalCenter: parent.verticalCenter; text: root.shown.text || ""; font: DS.body; color: DS.ink; wrapMode: Text.Wrap; width: Math.min(implicitWidth, Math.max(120, row.room), 560) }
            DSButton { id: offer; visible: !!root.shown.button; anchors.verticalCenter: parent.verticalCenter; text: root.shown.button || ""; kind: "outline"; onClicked: App.ui.notices.act() }
            IconButton { anchors.verticalCenter: parent.verticalCenter; size: 24; symbol: "xmark"; label: "Close"; onClicked: App.ui.notices.dismiss() }
        }
    }
}
