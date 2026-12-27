import QtQuick

/// Takes files and dragged items over a list or a grid, and says before which item they would land.
DropArea {
    id: root
    required property var bin
    property var view: null
    /// The items lie beside each other.
    property bool across: false
    /// The item in front of which the drop lands. Empty: at the end.
    property string target
    property string what
    function place(x, y) {
        if (!view || !view.count) { target = ""; return }
        const px = x + view.contentX, py = y + view.contentY, i = view.indexAt(px, py)
        if (i < 0) { target = ""; return }
        const it = view.itemAtIndex(i), second = it && (across ? px > it.x + it.width / 2 : py > it.y + it.height / 2)
        target = bin.items.keyAt(second ? i + 1 : i)
    }
    onEntered: d => { what = bin.accepts(d.formats); if (what !== "items" && what !== "files") { d.accepted = false; return } place(d.x, d.y) }
    onPositionChanged: d => place(d.x, d.y)
    onExited: target = ""
    onDropped: d => { const to = target; target = ""; if (bin.drop(what, d.urls, to)) d.accept(Qt.CopyAction) }
}
