import QtQuick
import QtQuick.Shapes
import Amvon.Design
import Amvon.Render

/// A slide as the audience sees it, with boxes that can be moved and resized.
/// `BoxCanvas { slide: page.slide; selected: page.box; onPicked: id => page.box = id; onEdited: s => page.slide = s }`
Card {
    id: root
    property var slide
    /// What to draw when the boxes only stand for it.
    property var picture: null
    /// The identifier of an object, or "".
    property string selected
    /// Another box was chosen; "": none.
    signal picked(string id)
    /// The slide with a box in another place. Comes many times during a drag.
    signal edited(var slide)
    signal dragFinished()
    readonly property real k: width / Math.max(1, boxes.size.width)
    readonly property alias dragging: root.busy
    property bool busy: false
    implicitWidth: 640
    implicitHeight: Math.round(width * boxes.size.height / Math.max(1, boxes.size.width))
    activeFocusOnTab: true
    Accessible.role: Accessible.Grouping
    Accessible.name: "Slide with boxes"
    // An arrow key moves the box by a point, with Shift by ten.
    Keys.onPressed: e => {
        const d = e.modifiers & Qt.ShiftModifier ? 10 : 1
        const by = { [Qt.Key_Left]: Qt.point(-d, 0), [Qt.Key_Right]: Qt.point(d, 0), [Qt.Key_Up]: Qt.point(0, -d), [Qt.Key_Down]: Qt.point(0, d) }[e.key]
        if (by && selected !== "") { edited(boxes.moved(selected, by)); e.accepted = true }
    }
    SlideBoxes { id: boxes; slide: root.slide }

    Rectangle { anchors.fill: parent; radius: root.radius; color: DS.bg }
    MouseArea { anchors.fill: parent; onPressed: { root.forceActiveFocus(); root.picked("") } }
    SlideThumbnail { anchors.fill: parent; radius: root.radius; slide: root.picture || root.slide }
    Item {
        anchors.fill: parent; clip: true
        Repeater {
            model: boxes.count
            Item {
                id: box
                required property int index
                readonly property var o: boxes.boxes[index] || { id: "", name: "", x: 0, y: 0, width: 0, height: 0, rotation: 0 }
                readonly property bool on: o.id !== "" && o.id === root.selected
                x: o.x * root.k; y: o.y * root.k; width: Math.max(4, o.width * root.k); height: Math.max(4, o.height * root.k); rotation: o.rotation
                Accessible.role: Accessible.Button; Accessible.name: o.name; Accessible.selectable: true; Accessible.selected: on
                Accessible.onPressAction: root.picked(o.id)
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
                Rectangle { anchors.fill: parent; visible: box.on; color: "transparent"; border.color: DS.ink; border.width: 1.5; antialiasing: box.rotation !== 0 }
                Grab { box: parent.o }
            }
        }
    }
    // The handle lies over everything, also outside of the slide, and stays within reach when the box does not.
    Item {
        readonly property var o: boxes.boxes.find(b => b.id !== "" && b.id === root.selected) || null
        visible: o !== null
        x: visible ? o.x * root.k : 0; y: visible ? o.y * root.k : 0
        width: visible ? Math.max(4, o.width * root.k) : 0; height: visible ? Math.max(4, o.height * root.k) : 0
        rotation: visible ? o.rotation : 0
        Rectangle {
            x: (parent.rotation === 0 ? Math.min(root.width - parent.x, parent.width) : parent.width) - 6; y: (parent.rotation === 0 ? Math.min(root.height - parent.y, parent.height) : parent.height) - 6
            width: 11; height: 11; radius: 5.5; color: DS.ink
            Accessible.role: Accessible.Indicator; Accessible.name: "Resize"
            Grab { anchors.margins: -5; box: parent.parent.o; resizes: true; cursorShape: Qt.SizeFDiagCursor }
        }
    }
    /// A drag tells how far it went from where it began, so nothing adds up along the way.
    component Grab: MouseArea {
        property var box
        property bool resizes: false
        property point start
        property var from: null
        property bool moving: false
        function stop() { if (moving) { moving = root.busy = false; root.dragFinished() } from = null }
        anchors.fill: parent; preventStealing: true
        onPressed: m => { root.forceActiveFocus(); start = mapToItem(root, m.x, m.y); from = { id: box.id, frame: Qt.rect(box.x, box.y, box.width, box.height) }; if (root.selected !== box.id) root.picked(box.id) }
        onPositionChanged: m => {
            const p = mapToItem(root, m.x, m.y), x = p.x - start.x, y = p.y - start.y
            if (!from || !(moving || Math.abs(x) + Math.abs(y) > 2)) return
            moving = root.busy = true
            root.edited(boxes.dragged(from.id, from.frame, Qt.point(x / root.k, y / root.k), resizes))
        }
        onReleased: stop()
        onCanceled: stop()
    }
}
