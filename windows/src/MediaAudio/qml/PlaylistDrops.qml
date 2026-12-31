import QtQuick
import Amvon.Design

/// Over a playlist: tracks and files go into it, another playlist goes before or behind it. A line shows where.
DropArea {
    id: root
    required property var bin
    required property string key
    /// The room between two of them.
    property real gap: 1
    property string what
    readonly property bool sorts: containsDrag && what === "playlist"
    /// What is dragged goes into the playlist.
    readonly property bool takes: containsDrag && !sorts
    readonly property bool isAfter: drag.y > height / 2
    anchors.fill: parent
    onEntered: d => { what = bin.accepts(d.formats); if (what === "") d.accepted = false }
    onDropped: d => { if (bin.dropOn(key, what, d.urls, isAfter)) d.accept(Qt.CopyAction) }
    Rectangle { visible: root.sorts; y: root.isAfter ? root.height + root.gap / 2 - 1 : -root.gap / 2 - 1; width: root.width; height: 2; radius: 1; color: DS.ink }
}
