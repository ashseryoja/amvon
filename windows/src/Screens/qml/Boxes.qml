import QtQuick
import QtQuick.Shapes
import Amvon.Design
import Amvon.Screens

/// Boxes on a canvas that can be picked, moved and resized with the mouse or the arrow keys. Used for stage layouts and masks.
/// The model has the role `row` with {id, name, x, y, width, height, note}; `note` is drawn on a box that has nothing to show. The picture behind them goes inside.
FocusScope {
    id: root
    property var model
    property size canvas: Qt.size(1920, 1080)
    property string selected
    property string label: "Boxes"
    default property alias picture: behind.data
    signal picked(string id)
    signal moved(string id, rect frame)
    signal removed(string id)
    /// Pixels of the window for one of the canvas.
    readonly property real k: width / Math.max(canvas.width, 1)
    implicitHeight: width * canvas.height / Math.max(canvas.width, 1)
    activeFocusOnTab: true
    Accessible.role: Accessible.Pane; Accessible.name: label
    property var guides: ({})
    readonly property var current: { model.count; for (let i = 0; i < boxes.count; ++i) { const b = boxes.itemAt(i); if (b && b.row.id === selected) return b.row } return null }
    function frame(r) { return Qt.rect(r.x, r.y, r.width, r.height) }
    function next(by) { const n = model.count; if (n === 0) return; let i = -1; for (let j = 0; j < n; ++j) if (model.at(j).id === selected) i = j; picked(model.at(i < 0 ? (by > 0 ? 0 : n - 1) : (i + by + n) % n).id) }
    function nudge(e, dx, dy) { if (!current) { e.accepted = false; return } const d = e.modifiers & Qt.ShiftModifier ? 10 : 1, f = frame(current); f.x += dx * d; f.y += dy * d; moved(selected, f) }
    Keys.onLeftPressed: e => nudge(e, -1, 0)
    Keys.onRightPressed: e => nudge(e, 1, 0)
    Keys.onUpPressed: e => nudge(e, 0, -1)
    Keys.onDownPressed: e => nudge(e, 0, 1)
    Keys.onDeletePressed: e => { if (current) removed(selected); else e.accepted = false }
    Keys.onEscapePressed: e => { if (current) picked(""); else e.accepted = false }
    // Tab goes from box to box and leaves the canvas after the last one.
    Keys.onTabPressed: e => { if (model.count > 0 && model.at(model.count - 1).id !== selected) next(1); else { e.accepted = false } }
    Keys.onBacktabPressed: e => { if (selected !== "" && model.count > 0 && model.at(0).id !== selected) next(-1); else e.accepted = false }
    Keys.onPressed: e => { if (e.key === Qt.Key_Backspace && current) { removed(selected); e.accepted = true } }

    Item { id: behind; anchors { fill: parent; margins: 1 } clip: true }
    MouseArea { anchors.fill: parent; onPressed: { root.forceActiveFocus(); root.picked("") } }
    Item {
        anchors.fill: parent; clip: true
        Repeater {
            id: boxes
            model: root.model
            Item {
                id: box
                required property var row
                readonly property bool on: row.id === root.selected
                x: row.x * root.k; y: row.y * root.k; width: Math.max(6, row.width * root.k); height: Math.max(6, row.height * root.k)
                Accessible.role: Accessible.Button; Accessible.name: row.name; Accessible.selected: on
                Accessible.onPressAction: root.picked(row.id)
                Rectangle { anchors.fill: parent; color: box.on ? DS.white(0.04) : "transparent"; border.color: DS.ink; border.width: box.on ? 1.5 : 0 }
                Shape {
                    visible: !box.on; anchors.fill: parent
                    ShapePath { strokeColor: DS.line2; strokeWidth: 1; fillColor: "transparent"; strokeStyle: ShapePath.DashLine; dashPattern: [3, 3]; startX: 0.5; startY: 0.5; PathLine { x: box.width - 0.5; y: 0.5 } PathLine { x: box.width - 0.5; y: box.height - 0.5 } PathLine { x: 0.5; y: box.height - 0.5 } PathLine { x: 0.5; y: 0.5 } }
                }
                Text { visible: box.row.note !== ""; anchors { fill: parent; margins: DS.space.xs } text: box.row.note; font: DS.small; fontSizeMode: Text.Fit; minimumPixelSize: 8; color: box.on ? DS.ink2 : DS.ink3; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; maximumLineCount: 1 }
                Grab { target: box.row; onDragged: (by, m) => { const r = BoxMath.moved(from, by, root.canvas, m.modifiers & Qt.ControlModifier ? 0 : 6 / root.k); root.guides = r; root.moved(box.row.id, r.frame) } }
            }
        }
        Rectangle { visible: root.guides.x !== undefined; x: (root.guides.x || 0) * root.k; width: 1; height: parent.height; color: DS.line3 }
        Rectangle { visible: root.guides.y !== undefined; y: (root.guides.y || 0) * root.k; height: 1; width: parent.width; color: DS.line3 }
    }
    // The handles lie over all boxes and may stand out of the canvas.
    Repeater {
        model: root.current ? 8 : 0
        Rectangle {
            id: knob
            required property int index
            readonly property var r: root.current || ({ x: 0, y: 0, width: 0, height: 0 })
            x: (r.x + [0, 0.5, 1, 1, 1, 0.5, 0, 0][index] * r.width) * root.k - 5; y: (r.y + [0, 0, 0, 0.5, 1, 1, 1, 0.5][index] * r.height) * root.k - 5
            width: 10; height: 10; radius: 5; color: DS.ink; border.color: Qt.rgba(0, 0, 0, 0.5)
            Grab {
                anchors.margins: -5; target: knob.r
                cursorShape: [Qt.SizeFDiagCursor, Qt.SizeVerCursor, Qt.SizeBDiagCursor, Qt.SizeHorCursor][knob.index % 4]
                onDragged: (by, m) => root.moved(root.selected, BoxMath.resized(from, knob.index, by, root.canvas, m.modifiers & Qt.ControlModifier ? 0 : 6 / root.k, !!(m.modifiers & Qt.ShiftModifier)))
            }
        }
    }
    Rectangle { anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: root.activeFocus && !root.current ? DS.line3 : DS.line2 }
    /// A drag tells how far it went from where it began, so nothing adds up along the way.
    component Grab: MouseArea {
        property var target
        property point start
        property rect from
        signal dragged(point by, var mouse)
        anchors.fill: parent; preventStealing: true
        onPressed: m => { root.forceActiveFocus(); if (target.id !== undefined) root.picked(target.id); start = mapToItem(root, m.x, m.y); from = root.frame(target) }
        onPositionChanged: m => { const p = mapToItem(root, m.x, m.y), by = Qt.point((p.x - start.x) / root.k, (p.y - start.y) / root.k); if (moving || Math.abs(p.x - start.x) + Math.abs(p.y - start.y) > 2) { moving = true; dragged(by, m) } }
        property bool moving: false
        onReleased: { moving = false; root.guides = {} }
        onCanceled: { moving = false; root.guides = {} }
    }
}
