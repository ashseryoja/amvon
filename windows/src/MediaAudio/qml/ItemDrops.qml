import QtQuick
import Amvon.Design

/// Takes files and dragged items over a list or a grid, and says before which item they would land. The line behind the last one is drawn here.
DropArea {
    id: root
    required property var bin
    property var view: null
    /// The items lie beside each other.
    property bool across: false
    /// The item in front of which the drop lands. Empty: at the end.
    property string target
    property string what
    readonly property bool isAtEnd: containsDrag && target === "" && view !== null && view.count > 0
    readonly property var last: isAtEnd ? view.itemAtIndex(view.count - 1) : null
    function place(x, y) {
        if (!view || !view.count) { target = ""; return }
        const px = x + view.contentX, py = y + view.contentY
        let i = view.indexAt(px, py)
        if (i < 0) i = view.indexAt(px, py + 2) // between two rows
        if (i < 0) { target = ""; return }
        const it = view.itemAtIndex(i), second = it && (across ? px > it.x + it.width / 2 : py > it.y + it.height / 2)
        target = bin.items.keyAt(second ? i + 1 : i)
    }
    Rectangle {
        visible: root.last !== null
        x: root.last ? root.last.x - root.view.contentX + (root.across ? root.last.width + 3 : 0) : 0
        y: root.last ? root.last.y - root.view.contentY + (root.across ? 0 : root.last.height - 0.5) : 0
        width: root.across || !root.last ? 2 : root.last.width; height: root.across && root.last ? root.last.width * 9 / 16 : 2
        radius: 1; color: DS.ink
    }
    onEntered: d => { what = bin.accepts(d.formats); if (what !== "items" && what !== "files") { d.accepted = false; return } place(d.x, d.y) }
    onPositionChanged: d => place(d.x, d.y)
    onExited: target = ""
    onDropped: d => { const to = target; target = ""; if (bin.drop(what, d.urls, to)) d.accept(Qt.CopyAction) }
}
