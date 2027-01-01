import QtQuick
import QtQuick.Controls.Basic
import Amvon.Core
import Amvon.Design
import Amvon.ShowUI

/// The slides themselves. One area above all of them takes the mouse, so the cells stay light.
FocusScope {
    id: page
    readonly property real gap: 14
    readonly property bool isText: Show.options.style === "text"
    readonly property bool isList: Show.options.style === "list"
    // Set together by `measure`, so that the page can keep its place.
    property int columns: 1
    property real cell: 100
    property real margin: DS.space.xl
    property real pitch: 100
    property real rowHeight: 100
    property real cellHeight: 100
    property real pictureHeight: 40
    property real wordsHeight: 120
    readonly property real wordsLine: Math.ceil(metrics.height) + 2
    /// In the list: where the picture starts, after the margin, the number and the colour of the group.
    readonly property real lead: 3 * DS.space.l + 26 + 3
    readonly property alias view: grid
    clip: true
    FontMetrics { id: metrics; font: DS.text(14) }

    function measure() {
        if (width < 60) return
        const keep = anchorRow(), was = keep >= 0 ? topOf(keep) - grid.contentY : 0
        let n = 1, c = 0, l = 0, h = 0, all = 0, p = 40
        if (isList) {
            p = Math.max(40, Math.min(110, Show.options.size * 0.3)); l = DS.space.m; c = width - 2 * l; h = Math.round(Math.max(p, 50) + 10); all = h + 2
        } else {
            const wish = isText ? Math.max(Show.options.size, 200) : Show.options.size, room = width - 2 * DS.space.xl
            n = Math.max(1, Math.floor((room + gap) / (wish + gap)))
            c = Math.min((room - gap * (n - 1)) / n, wish * 1.6)
            l = (width - n * c - (n - 1) * gap) / 2
            if (isText) wordsHeight = Math.max(96, Show.looks.mostLines(c - 2 * DS.space.l, DS.text(14)) * wordsLine) + 2 * DS.space.l
            h = (isText ? wordsHeight : Math.round(c / Show.slides.aspect)) + 2 * DS.space.s + 23; all = h + DS.space.l
        }
        pictureHeight = p; columns = n; cell = c; margin = l; cellHeight = h; pitch = width / n - 0.01; rowHeight = all
        if (keep < 0 || !grid.count) return
        grid.forceLayout()
        const y = clamp(topOf(keep) - was)
        if (y !== grid.contentY) { glide.stop(); grid.contentY = y }
    }
    /// The slide that must not move while the cells change: the one on air or selected if it is in sight, otherwise the first one that is.
    function anchorRow() {
        if (!grid.count) return -1
        const now = Show.currentRow()
        if (now >= 0 && isSeen(now)) return now
        return Math.max(0, Math.min(grid.count - 1, Math.floor(Math.max(0, grid.contentY + rowHeight / 2) / rowHeight) * columns))
    }
    function topOf(row) { return Math.floor(row / columns) * rowHeight }
    function clamp(y) { const low = -grid.topMargin; return Math.max(low, Math.min(Math.max(low, Math.ceil(grid.count / columns) * rowHeight + grid.bottomMargin - grid.height), y)) }
    function isSeen(row) { const y = topOf(row) - grid.contentY; return y >= -1 && y + cellHeight <= grid.height + 1 }
    /// Moves the page only as far as needed.
    function reveal(row, start) {
        if (row < 0 || row >= grid.count) return
        const y = topOf(row), low = y - grid.topMargin, high = y + cellHeight + grid.bottomMargin - grid.height
        if (start) { glide.stop(); grid.contentY = clamp(row < columns ? -grid.topMargin : y + cellHeight / 2 - grid.height / 2); return }
        const now = glide.running ? glide.to : grid.contentY, to = clamp(Math.min(low, Math.max(high, now)))
        if (Math.abs(to - now) < 1) return
        wheel.glide.stop(); glide.stop()
        if (DS.base === 0) { grid.contentY = to; return }
        glide.to = to; glide.start()
    }
    /// The slide under a point of the board, or −1 between them. `near`: the closest one.
    function rowAt(x, y, near) {
        if (!grid.count) return -1
        const cx = x - margin, cy = y + grid.contentY, wide = cell + gap
        let c = Math.floor(cx / wide), r = Math.floor(cy / rowHeight)
        if (near) { c = Math.max(0, Math.min(columns - 1, c)); r = Math.max(0, r); return Math.min(grid.count - 1, r * columns + c) }
        if (c < 0 || c >= columns || r < 0 || cx - c * wide > cell || cy - r * rowHeight > cellHeight) return -1
        const i = r * columns + c
        return i < grid.count ? i : -1
    }
    function showRow(row) { Show.showRow(row) }
    /// The picture of a slide, in the window.
    function pictureOf(row) {
        const shape = Show.slides.shapeOf(row), y = topOf(row) - grid.contentY
        if (isList) { const w = Math.min(pictureHeight * 16 / 9, pictureHeight * shape); return mapToItem(null, margin + lead + (pictureHeight * 16 / 9 - w) / 2, y + (cellHeight - w / shape) / 2, w, w / shape) }
        return mapToItem(null, margin + (row % columns) * (cell + gap), y, cell, cell / shape)
    }
    function openMenu(row) { menu.of(row < 0 ? "board" : "slide", row < 0 ? null : Show.slides.idAt(row)) }
    function explain(item, words) { if (words) { tip.parent = item; tip.text = words; tip.shown = true } else if (tip.parent === item) tip.shown = false }

    onWidthChanged: measure()
    onIsTextChanged: measure()
    onIsListChanged: measure()
    Connections { target: Show.options; function onChanged() { page.measure() } }
    Connections { target: Show.slides; function onChanged() { page.measure() } }
    Connections {
        target: Show
        function onReveal(row, start) { page.reveal(row, start) }
        function onWantsKeys() { grid.forceActiveFocus() }
        function onQuickWanted(row) { quick.row = row; quick.tries = 30; quick.last = NaN; quick.restart() }
    }
    Component.onCompleted: { measure(); reveal(Show.currentRow(), true) }

    GridView {
        id: grid
        anchors.fill: parent
        focus: true
        model: Show.slides
        cellWidth: page.pitch; cellHeight: page.rowHeight
        topMargin: page.isList ? DS.space.m : DS.space.xl; bottomMargin: page.isList ? DS.space.m - 2 : DS.space.xl - DS.space.l
        boundsBehavior: Flickable.StopAtBounds
        acceptedButtons: Qt.NoButton
        reuseItems: true
        cacheBuffer: 400
        keyNavigationEnabled: false
        delegate: page.isList ? rowPart : cellPart
        ScrollBar.vertical: SlimScrollBar {}
        WheelScroll { id: wheel; flickable: grid }
        Component { id: cellPart; SlideCell { board: page } }
        Component { id: rowPart; SlideRow { board: page } }
        Keys.onPressed: e => { if (e.key === Qt.Key_Menu || (e.key === Qt.Key_F10 && e.modifiers & Qt.ShiftModifier)) { page.openMenu(Show.currentRow()); e.accepted = true } }

        MouseArea {
            id: area
            parent: grid
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            /// What was pressed: a slide, or −1 for the ground between them.
            property int from: -1
            property point start
            property point corner
            property bool framing: false
            property bool adding: false
            property bool idle: true
            function drawFrame() {
                const x = Math.min(start.x, mouseX), y = Math.min(corner.y, mouseY + grid.contentY)
                band.x = x; band.y = y - grid.contentY; band.width = Math.abs(mouseX - start.x); band.height = Math.abs(mouseY + grid.contentY - corner.y)
                Show.selection.frame(Qt.rect(x - page.margin, y, band.width, band.height), page.columns, Qt.size(page.isList ? page.pitch : page.cell + page.gap, page.rowHeight), Qt.size(page.cell, page.cellHeight), adding)
            }
            onPressed: m => {
                grid.forceActiveFocus()
                // A finger moves the page, a mouse takes slides or draws a frame.
                preventStealing = m.source === Qt.MouseEventNotSynthesized
                from = page.rowAt(m.x, m.y, false); start = Qt.point(m.x, m.y); corner = Qt.point(m.x, m.y + grid.contentY); framing = false; idle = !preventStealing || m.button !== Qt.LeftButton
            }
            onPositionChanged: m => {
                if (framing) { drawFrame(); return }
                if (idle || !pressed || Math.abs(m.x - start.x) + Math.abs(m.y - start.y) < Application.styleHints.startDragDistance) return
                if (from >= 0) { idle = true; Show.drag.start(from, area); return }
                adding = !!(m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)); framing = true
                Show.selection.beginFrame(); drawFrame()
            }
            onReleased: framing = false
            onCanceled: framing = false
            onClicked: m => {
                if (m.button === Qt.RightButton) { page.openMenu(page.rowAt(m.x, m.y, false)); return }
                if (Math.abs(m.x - start.x) + Math.abs(m.y - start.y) >= Application.styleHints.startDragDistance && idle === false && from < 0) return
                const r = page.rowAt(m.x, m.y, false)
                if (r < 0 || r === from) Show.clickRow(r, m.modifiers, 1)
            }
            onDoubleClicked: m => { const r = page.rowAt(m.x, m.y, false); if (m.button === Qt.LeftButton && r >= 0) Show.clickRow(r, m.modifiers, 2) }
            // At the edge the page moves on under the frame.
            FrameAnimation {
                running: area.framing && (area.mouseY < 24 || area.mouseY > area.height - 24)
                onTriggered: { const by = area.mouseY < 24 ? area.mouseY - 24 : area.mouseY - (area.height - 24); grid.contentY = page.clamp(grid.contentY + by * 12 * frameTime); area.drawFrame() }
            }
            Rectangle { id: band; visible: area.framing; radius: 4; color: DS.white(0.06); border.color: DS.line3 }
        }
    }
    NumberAnimation { id: glide; target: grid; property: "contentY"; duration: DS.base; easing.type: Easing.OutCubic }
    Connections { target: wheel; function onWheel() { glide.stop() } }
    DropZone {
        anchors.fill: parent
        takes: ["slides", "things"]
        scrolls: grid
        function point(x, y, kind) {
            const r = page.rowAt(x, y, kind === "slides")
            if (kind !== "slides") { Show.drag.hold(r, 3); return r }
            const past = page.isList ? y + grid.contentY - page.topOf(r) > page.cellHeight / 2 : x - page.margin - (r % page.columns) * (page.cell + page.gap) > page.cell / 2 || Math.floor((y + grid.contentY) / page.rowHeight) > Math.floor(r / page.columns)
            Show.drag.hold(r, past ? 2 : 1)
            return r
        }
        onHeld: (x, y, kind) => point(x, y, kind)
        onLeaving: Show.drag.hold(-1, 0)
        onDropped: (x, y, kind, copying) => { const r = point(x, y, kind); if (kind === "slides") Show.drag.dropSlides(copying); else Show.drag.dropThings(r) }
    }
    // The page may still be gliding to the slide that is to be edited.
    Timer {
        id: quick
        property int row: -1
        property int tries: 0
        property real last: NaN
        interval: 40
        onTriggered: {
            if (grid.contentY !== last && tries-- > 0) { last = grid.contentY; restart(); return }
            Show.openQuickEdit(row, page.pictureOf(row), page.mapToItem(null, 0, 0, page.width, page.height))
        }
    }
    MenuTree { id: menu }
    Tip { id: tip }
}
