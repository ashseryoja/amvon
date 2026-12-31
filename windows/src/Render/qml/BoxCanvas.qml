import QtQuick
import QtQuick.Shapes
import Amvon.Design
import Amvon.Render

/// Boxes over a picture that can be chosen, moved and resized with the mouse or the arrow keys. While one is dragged, lines show what it is in line with.
/// Ctrl switches the lines off for once, Shift keeps the proportions. Tab goes from box to box and then on, Esc lets go of the box. The picture behind them goes inside.
/// `BoxCanvas { canvas: page.size; boxes: page.boxes; selected: page.box; onPicked: id => page.box = id; onMoved: (id, frame) => page.place(id, frame); SlideThumbnail { … } }`
FocusScope {
    id: root
    property size canvas: Qt.size(1920, 1080)
    /// [{id, name, x, y, width, height, rotation, note}] in points of the canvas, back to front. `note`: words on a box that has nothing to show.
    property var boxes: []
    property var selected: ""
    property string label: "Boxes"
    /// Delete takes the box away.
    property bool removable: false
    /// One box is always chosen.
    property bool keepsOne: false
    readonly property bool dragging: lines !== null
    default property alias picture: behind.data
    /// "": none.
    signal picked(var id)
    /// Comes many times during a drag.
    signal moved(var id, rect frame)
    signal removed(var id)
    signal dragFinished()
    /// Pixels of the window for a point of the canvas.
    readonly property real k: width / Math.max(canvas.width, 1)
    readonly property int at: boxes.findIndex(b => b.id === selected)
    readonly property var current: at >= 0 ? boxes[at] : null
    property var lines: null
    implicitHeight: width * canvas.height / Math.max(canvas.width, 1)
    activeFocusOnTab: true
    Accessible.role: Accessible.Pane; Accessible.name: label
    function nudge(e, dx, dy) { if (!current) { e.accepted = false; return } const d = e.modifiers & Qt.ShiftModifier ? 10 : 1; moved(current.id, Qt.rect(current.x + dx * d, current.y + dy * d, current.width, current.height)) }
    function step(e, by) { const n = at < 0 ? by > 0 ? 0 : boxes.length - 1 : at + by; if (n < 0 || n >= boxes.length) e.accepted = false; else picked(boxes[n].id) }
    function remove(e) { if (current && removable) removed(current.id); else e.accepted = false }
    Keys.onLeftPressed: e => nudge(e, -1, 0)
    Keys.onRightPressed: e => nudge(e, 1, 0)
    Keys.onUpPressed: e => nudge(e, 0, -1)
    Keys.onDownPressed: e => nudge(e, 0, 1)
    Keys.onTabPressed: e => step(e, 1)
    Keys.onBacktabPressed: e => step(e, -1)
    Keys.onDeletePressed: e => remove(e)
    Keys.onEscapePressed: e => { if (current && !keepsOne) picked(""); else e.accepted = false }
    Keys.onPressed: e => { if (e.key === Qt.Key_Backspace) { e.accepted = true; remove(e) } }

    Item { id: behind; anchors.fill: parent; clip: true }
    MouseArea { anchors.fill: parent; onPressed: { root.forceActiveFocus(); if (!root.keepsOne) root.picked("") } }
    // A box that sticks out covers nothing around the canvas.
    Item {
        anchors.fill: parent; clip: true
        Repeater {
            model: root.boxes.length
            Item {
                id: box
                required property int index
                readonly property var o: root.boxes[index] || { id: "", name: "", x: 0, y: 0, width: 0, height: 0 }
                readonly property bool on: index === root.at
                x: o.x * root.k; y: o.y * root.k; width: Math.max(6, o.width * root.k); height: Math.max(6, o.height * root.k); rotation: o.rotation || 0
                Accessible.role: Accessible.Button; Accessible.name: o.name; Accessible.selectable: true; Accessible.selected: on
                Accessible.onPressAction: root.picked(o.id)
                Rectangle { anchors.fill: parent; visible: box.on; color: DS.white(0.04); border.color: DS.ink; border.width: 1.5; antialiasing: box.rotation !== 0 }
                Shape {
                    visible: !box.on; anchors.fill: parent
                    ShapePath {
                        strokeColor: DS.line2; strokeWidth: 1; fillColor: "transparent"; strokeStyle: ShapePath.DashLine; dashPattern: [3, 3]
                        startX: 0.5; startY: 0.5
                        PathLine { x: box.width - 0.5; y: 0.5 }
                        PathLine { x: box.width - 0.5; y: box.height - 0.5 }
                        PathLine { x: 0.5; y: box.height - 0.5 }
                        PathLine { x: 0.5; y: 0.5 }
                    }
                }
                Text { visible: text !== ""; anchors { fill: parent; margins: DS.space.xs } text: box.o.note || ""; font: DS.small; fontSizeMode: Text.Fit; minimumPixelSize: 8; color: box.on ? DS.ink2 : DS.ink3; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; maximumLineCount: 1 }
                Grab { box: parent.o; place: (from, by, snap) => BoxMath.moved(from, by, root.canvas, root.boxes, snap) }
            }
        }
    }
    AlignmentLines { anchors.fill: parent; canvas: root.canvas; lines: root.lines }
    // The handles lie over all boxes, whole also at the edge, and stay within reach when the box does not.
    Item {
        visible: root.current !== null
        x: visible ? root.current.x * root.k : 0; y: visible ? root.current.y * root.k : 0
        width: visible ? Math.max(6, root.current.width * root.k) : 0; height: visible ? Math.max(6, root.current.height * root.k) : 0
        rotation: visible ? root.current.rotation || 0 : 0
        Repeater {
            model: 8
            Rectangle {
                id: knob
                required property int index
                function within(v, from, room) { return parent.rotation === 0 ? Math.max(-from, Math.min(room - from, v)) : v }
                x: within([0, 0.5, 1, 1, 1, 0.5, 0, 0][index] * parent.width, parent.x, root.width) - 5; y: within([0, 0, 0, 0.5, 1, 1, 1, 0.5][index] * parent.height, parent.y, root.height) - 5
                width: 10; height: 10; radius: 5; color: DS.ink; border.color: Qt.rgba(0, 0, 0, 0.5)
                Accessible.ignored: true
                Grab {
                    anchors.margins: -5; box: root.current; keepsShape: true
                    cursorShape: [Qt.SizeFDiagCursor, Qt.SizeVerCursor, Qt.SizeBDiagCursor, Qt.SizeHorCursor][(knob.index + Math.round((root.current && root.current.rotation || 0) / 45) + 8) % 4]
                    place: (from, by, snap, shape) => BoxMath.resized(from, knob.index, by, root.canvas, root.boxes, snap, shape)
                }
            }
        }
    }
    Rectangle { visible: root.activeFocus && root.at < 0; anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: DS.line3 }
    /// A drag tells how far it went from where it began, so nothing adds up along the way.
    component Grab: MouseArea {
        property var box
        property bool keepsShape: false
        property var place
        property point start
        property var from: null
        property bool moving: false
        function stop() { if (moving) { moving = false; root.lines = null; root.dragFinished() } from = null }
        anchors.fill: parent; preventStealing: true
        onPressed: m => { root.forceActiveFocus(); start = mapToItem(root, m.x, m.y); from = box; if (root.selected !== box.id) root.picked(box.id) }
        onPositionChanged: m => {
            const p = mapToItem(root, m.x, m.y), x = p.x - start.x, y = p.y - start.y
            if (!from || !moving && Math.abs(x) + Math.abs(y) <= 2) return
            moving = true
            const r = place(from, Qt.point(x / root.k, y / root.k), m.modifiers & Qt.ControlModifier ? 0 : 6 / root.k, !!(m.modifiers & Qt.ShiftModifier))
            root.lines = r
            root.moved(from.id, r.frame)
        }
        onReleased: stop()
        onCanceled: stop()
    }
}
