import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// The size of slides: usual ones, or two numbers. `onChanged: s => model.size = s`
RowLayout {
    id: root
    property size size: Qt.size(1920, 1080)
    signal changed(size size)
    readonly property var usual: [{ value: "1920x1080", title: "1920 × 1080 (16:9)" }, { value: "3840x2160", title: "3840 × 2160 (16:9)" }, { value: "1280x720", title: "1280 × 720 (16:9)" }, { value: "1920x1200", title: "1920 × 1200 (16:10)" }, { value: "1024x768", title: "1024 × 768 (4:3)" }, { value: "1080x1920", title: "1080 × 1920 (9:16)" }]
    readonly property string now: Math.round(size.width) + "x" + Math.round(size.height)
    property bool isCustom: false
    readonly property bool own: isCustom || !usual.some(u => u.value === now)
    spacing: DS.space.s
    Select { implicitWidth: 180; items: root.usual.concat([{ value: "", title: "Custom" }]); value: root.own ? "" : root.now; onPicked: v => { root.isCustom = v === ""; if (v) { const p = v.split("x"); root.changed(Qt.size(Number(p[0]), Number(p[1]))) } } }
    NumberBox { visible: root.own; Accessible.name: "Width"; value: root.size.width; from: 16; to: 16384; onChanged: v => root.changed(Qt.size(v, root.size.height)) }
    Text { visible: root.own; text: "×"; font: DS.body; color: DS.ink3 }
    NumberBox { visible: root.own; Accessible.name: "Height"; value: root.size.height; from: 16; to: 16384; onChanged: v => root.changed(Qt.size(root.size.width, v)) }
}
