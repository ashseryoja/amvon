import QtQuick
import QtQuick.Layouts
import QtCore
import Amvon.Core
import Amvon.Design

/// Lays out whatever the modules registered. It knows nothing about any single feature.
/// Modules draw their content only: the shell gives each one its floating panel.
Item {
    id: root
    property real buttonsLeft: 0
    property real buttonsRight: 0
    function openMenu() { menuButton.clicked(); mainMenu.currentIndex = 0 }
    property var slots: read()
    function read() { const r = {}; for (const s of ["mode", "sidebar", "bottom", "preview", "transport", "tool", "window", "toolbar", "center"]) r[s] = App.ui.entries(s); return r }
    Connections { target: App.ui; function onEntriesChanged() { root.slots = root.read() } function onNotice(text, isError) { notice.show(text, isError) } }
    /// With the library, the preview and the bins around.
    readonly property bool show: App.ui.mode === "show" || App.ui.mode === "browser"
    readonly property real smallestWidth: show ? settings.sidebar + settings.tools + 452 : 960
    readonly property real smallestHeight: Math.max(560, settings.bottom + 300)
    Settings { id: settings; category: "Layout"; property real sidebar: 248; property real tools: 328; property real bottom: 216 }

    // MARK: Bar
    Item {
        id: bar
        width: parent.width; height: 48
        RowLayout {
            id: left
            anchors { left: parent.left; leftMargin: root.buttonsLeft || 8; verticalCenter: parent.verticalCenter }
            spacing: DS.space.m
            IconButton { id: menuButton; symbol: "line.3.horizontal"; label: "Menu"; key: "F10"; onClicked: mainMenu.popup(menuButton, 0, menuButton.height + 6); MainMenu { id: mainMenu } }
            Segments {
                visible: items.length > 1
                items: root.slots.mode.filter(m => m.order < 100).map(m => ({ value: m.id, title: m.title, symbol: m.symbol }))
                value: App.ui.mode
                onPicked: v => App.ui.mode = v
            }
            // A piece that is of no use now leaves no gap.
            Repeater { model: root.slots.toolbar; Loader { required property var modelData; source: modelData.view; visible: item?.useful ?? true } }
        }
        // In the middle of the window as long as the sides leave room for it.
        RowLayout {
            anchors.verticalCenter: parent.verticalCenter
            x: Math.min(Math.max((bar.width - width) / 2, left.x + left.width + 8), right.x - 8 - width)
            spacing: DS.space.m
            Repeater { model: root.slots.center; Loader { required property var modelData; source: modelData.view } }
        }
        RowLayout {
            id: right
            anchors { right: parent.right; rightMargin: (root.buttonsRight ? root.buttonsRight + DS.space.s : DS.space.l); verticalCenter: parent.verticalCenter }
            spacing: DS.space.m
            Repeater { model: root.slots.window.filter(w => w.order <= 50); IconButton { required property var modelData; symbol: modelData.symbol; label: modelData.title; onClicked: App.ui.openWindow(modelData.id) } }
            IconButton {
                id: more
                readonly property var rest: root.slots.window.filter(w => w.order > 50 && w.order < 200)
                visible: rest.length > 0; symbol: "ellipsis"; label: "More windows"; onClicked: moreMenu.popup(more, 0, more.height + 6)
                DSMenu { id: moreMenu; Instantiator { model: more.rest; delegate: DSMenuItem { required property var modelData; text: modelData.title; symbol: modelData.symbol; onTriggered: App.ui.openWindow(modelData.id) } onObjectAdded: (i, o) => moreMenu.insertItem(i, o); onObjectRemoved: (i, o) => moreMenu.removeItem(o) } }
            }
            IconButton { symbol: "gearshape"; label: "Settings"; key: Fonts.main + ","; onClicked: App.ui.openWindow("settings") }
            Hairline { vertical: true; Layout.fillHeight: false; Layout.preferredHeight: 18 }
            Air { title: "Audience"; on: App.live.audienceEnabled; onClicked: App.live.audienceEnabled = !App.live.audienceEnabled }
            Air { title: "Stage"; on: App.live.stageEnabled; onClicked: App.live.stageEnabled = !App.live.stageEnabled }
        }
    }

    // MARK: Panels
    Item {
        anchors { fill: parent; topMargin: 48; leftMargin: 8; rightMargin: 8; bottomMargin: 8 }
        ColumnLayout {
            id: sidebar
            visible: root.show && root.slots.sidebar.length > 0
            width: visible ? settings.sidebar : 0; height: parent.height; spacing: 8
            Repeater { model: root.slots.sidebar; Panel { required property var modelData; Layout.fillWidth: true; Layout.fillHeight: true; Loader { anchors.fill: parent; source: parent.parent.modelData ? parent.parent.modelData.view : modelData.view } } }
        }
        ResizeGap { id: gap1; visible: sidebar.visible; x: sidebar.width; height: parent.height; width: visible ? 8 : 0; value: settings.sidebar; from: 190; to: 420; onDragged: v => settings.sidebar = v }
        Item {
            id: middle
            x: gap1.x + gap1.width; width: (tools.visible ? gap2.x : parent.width) - x; height: parent.height
            Panel {
                width: parent.width; height: parent.height - (bins.visible ? settings.bottom + 8 : 0)
                // Pages stay alive once they were open: going back is instant.
                Repeater {
                    model: root.slots.mode
                    Loader { required property var modelData; anchors.fill: parent; visible: modelData.id === App.ui.mode; focus: visible; active: visible || status === Loader.Ready; source: modelData.view }
                }
                EmptyState { anchors.fill: parent; visible: !root.slots.mode.some(m => m.id === App.ui.mode); symbol: "square.dashed"; title: "Nothing here yet"; hint: "No module provides this view." }
            }
            ResizeGap { visible: bins.visible; vertical: false; inverted: true; width: parent.width; y: bins.y - 8; value: settings.bottom; from: 120; to: 460; onDragged: v => settings.bottom = v }
            RowLayout {
                id: bins
                visible: root.show && root.slots.bottom.length > 0
                width: parent.width; height: settings.bottom; y: parent.height - height; spacing: 8
                Repeater { model: root.slots.bottom; Panel { id: bin; required property var modelData; Layout.fillWidth: true; Layout.fillHeight: true; Loader { anchors.fill: parent; source: bin.modelData.view } } }
            }
        }
        ResizeGap { id: gap2; visible: tools.visible; x: tools.x - 8; height: parent.height; value: settings.tools; from: 280; to: 520; inverted: true; onDragged: v => settings.tools = v }
        ColumnLayout {
            id: tools
            visible: root.show && root.slots.preview.length + root.slots.transport.length + root.slots.tool.length > 0
            width: settings.tools; height: parent.height; x: parent.width - width; spacing: 8
            Repeater { model: root.slots.preview.concat(root.slots.transport); Panel { id: upper; required property var modelData; Layout.fillWidth: true; implicitHeight: view.implicitHeight; visible: implicitHeight > 0; Loader { id: view; width: parent.width; source: upper.modelData.view } } }
            Panel {
                id: tool
                Layout.fillWidth: true; Layout.fillHeight: true
                visible: root.slots.tool.length > 0
                readonly property var current: root.slots.tool.find(t => t.id === App.ui.tool) || root.slots.tool[0] || null
                RowLayout {
                    id: tabs
                    x: DS.space.s; y: DS.space.s; width: parent.width - 2 * DS.space.s; spacing: 2
                    Repeater { model: root.slots.tool; Item { id: tab; required property var modelData; Layout.fillWidth: true; implicitHeight: DS.height.control; IconButton { anchors.centerIn: parent; symbol: tab.modelData.symbol; label: tab.modelData.title; active: tool.current && tool.current.id === tab.modelData.id; onClicked: App.ui.tool = tab.modelData.id } } }
                }
                Hairline { y: tabs.y + tabs.height + DS.space.s; width: parent.width }
                Loader { anchors { fill: parent; topMargin: tabs.y + tabs.height + DS.space.s + 1 } source: tool.current ? tool.current.view : "" }
            }
            Item { visible: !tool.visible; Layout.fillHeight: true }
        }
    }

    Notice { id: notice; anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 24 } }
}
