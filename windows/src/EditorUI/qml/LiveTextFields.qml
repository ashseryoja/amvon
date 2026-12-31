import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Words that come from somewhere else while the slide is on air.
ColumnLayout {
    id: root
    property var sheet
    readonly property var link: sheet.now.link
    // The numbers of `LinkKind`.
    readonly property int element: 4
    readonly property int timer: 5
    readonly property int clock: 6
    spacing: DS.space.m
    function choose(kind) {
        const list = kind === timer ? sheet.menu("timers") : kind === element ? sheet.menu("objects") : []
        sheet.set("link", list.length ? { kind: kind, id: list[0].id, name: list[0].title } : { kind: kind })
    }
    MenuButton { Layout.fillWidth: true; implicitWidth: 72; label: "Live source"; text: root.link === undefined ? "None" : root.link.title; entries: () => root.sheet.menu("links"); onChosen: id => root.choose(Number(id)) }
    Remark { visible: root.link !== undefined && root.link.kind < 0; text: "The link is kept, and the stored words are shown." }
    MenuButton {
        Layout.fillWidth: true; implicitWidth: 72
        id: target
        readonly property bool isTimer: root.link !== undefined && root.link.kind === root.timer
        visible: root.link !== undefined && (isTimer || root.link.kind === root.element)
        label: isTimer ? "Timer" : "Object"
        text: root.link !== undefined && root.link.target || ""
        entries: () => root.sheet.menu(isTimer ? "timers" : "objects").map(i => ({ id: i.id, title: i.title, checked: i.title === text }))
        onChosen: id => { for (const i of root.sheet.menu(isTimer ? "timers" : "objects")) if (i.id === id) root.sheet.set("link", { kind: root.link.kind, id: i.id, name: i.title }) }
    }
    ColumnLayout {
        visible: root.link !== undefined && root.link.kind === root.clock
        spacing: DS.space.m
        SheetChoice { label: "Date"; value: root.link ? root.link.date : 0; items: [[0, "No date"], [1, "Short date"], [2, "Medium date"], [3, "Long date"], [4, "Full date"]]; onPicked: v => root.sheet.set("link", { date: v }) }
        SheetChoice { label: "Time"; value: root.link ? root.link.time : 0; items: [[0, "No time"], [1, "Hours and minutes"], [2, "With seconds"]]; onPicked: v => root.sheet.set("link", { time: v }) }
        Toggle { Layout.fillWidth: true; text: "24 hours"; checked: root.link !== undefined && root.link.is24 === true; onToggled: root.sheet.set("link", { is24: checked }) }
    }
}
