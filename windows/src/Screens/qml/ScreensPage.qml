import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Screens

/// All screens on the left, the chosen one on the right: its outputs as boxes, and below them the settings of the chosen output.
RowLayout {
    id: root
    readonly property var page: Setup.screens
    readonly property var screen: page.screen
    readonly property var target: page.target
    spacing: 0
    // From the last audience screen on to the first of the stage.
    function step(by) {
        const all = []
        for (const m of [page.audience, page.stage]) for (let i = 0; i < m.count; ++i) all.push(m.at(i))
        const now = all.findIndex(r => r.selected), next = all[Math.max(0, Math.min(all.length - 1, now + by))]
        if (next) page.choose(next.id)
    }
    ColumnLayout {
        Layout.preferredWidth: 240; Layout.minimumWidth: 240; Layout.maximumWidth: 240; Layout.fillHeight: true
        spacing: 0
        ScrollColumn {
            Layout.fillWidth: true; Layout.fillHeight: true
            inset: DS.space.m; spacing: DS.space.l
            ScreenGroup { title: "Audience"; model: root.page.audience; on: App.live.audienceEnabled; onToggled: v => App.live.audienceEnabled = v; onStep: by => root.step(by) }
            ScreenGroup { title: "Stage"; isStage: true; model: root.page.stage; on: App.live.stageEnabled; onToggled: v => App.live.stageEnabled = v; onStep: by => root.step(by) }
        }
        Hairline {}
        ColumnLayout {
            Layout.fillWidth: true; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl; Layout.topMargin: DS.space.m; Layout.bottomMargin: DS.space.m
            spacing: DS.space.xs
            Toggle { id: identify; Layout.fillWidth: true; text: "Identify displays"; checked: Setup.identifying; onToggled: { Setup.identifying = checked; checked = Qt.binding(() => Setup.identifying) } Tip { text: "Shows a number on every display"; shown: identify.hovered } }
            SetupChoice { visible: !!root.screen.id; Layout.fillWidth: true; label: "Test picture on " + (root.screen.name || ""); name: "pattern"; text: root.screen.pattern ? "Test: " + root.screen.pattern : "Test picture" }
        }
    }
    Hairline { vertical: true }
    Item {
        Layout.fillWidth: true; Layout.fillHeight: true
        EmptyState { anchors.fill: parent; visible: !root.screen.id; symbol: "display"; title: "No screens yet"; hint: "Add one with the plus beside Audience or Stage: a display, a window or an NDI signal." }
        ColumnLayout {
            anchors.fill: parent; visible: !!root.screen.id
            spacing: 0
            RowLayout {
                Layout.fillWidth: true; Layout.preferredHeight: 56; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl
                spacing: DS.space.l
                NameBox { Layout.fillWidth: true; Layout.minimumWidth: 100; Layout.maximumWidth: implicitWidth; name: root.screen.name || ""; onRenamed: t => root.page.put("name", t) }
                Text { text: root.screen.size || ""; font: DS.small; color: DS.ink3 }
                Item { Layout.fillWidth: true }
                RowLayout {
                    visible: !!root.screen.isStage; spacing: DS.space.s
                    Text { text: "Layout"; font: DS.body; color: DS.ink2 }
                    SetupChoice { implicitWidth: 170; label: "Stage layout"; name: "stageLayout"; text: root.screen.layout || "" }
                    IconButton { symbol: "pencil"; label: "Edit layout"; onClicked: root.page.editLayout() }
                }
                Text { visible: !root.screen.isStage; text: "Background"; font: DS.body; color: DS.ink2 }
                ColorWell { visible: !root.screen.isStage; label: "Background"; color: root.screen.background || "#000000"; onPicked: c => root.page.put("background", c) }
                IconMenu { symbol: "ellipsis"; label: "More"; name: "screen"; argument: root.screen.id || "" }
            }
            Hairline {}
            ArrangementBar { Layout.fillWidth: true; Layout.preferredHeight: 48; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl; screen: root.screen }
            OutputWall { Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 170; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl; Layout.bottomMargin: DS.space.l }
            Hairline {}
            ColumnLayout {
                Layout.fillWidth: true; Layout.preferredHeight: 292; Layout.maximumHeight: 292
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true; Layout.preferredHeight: 52; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl
                    spacing: DS.space.l
                    Text { Layout.fillWidth: true; text: root.target.title || ""; font: DS.title; color: DS.ink; elide: Text.ElideMiddle }
                    Segments { items: [{ value: "hardware", title: "Hardware" }, { value: "colour", title: "Colour" }, { value: "corners", title: "Corners" }, { value: "alpha", title: "Alpha key" }]; value: root.page.tab; onPicked: v => root.page.tab = v }
                }
                Flickable {
                    id: tabs
                    Layout.fillWidth: true; Layout.fillHeight: true
                    contentWidth: width; contentHeight: inside.implicitHeight + DS.space.xl
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: tabs }
                    ColumnLayout {
                        id: inside
                        x: DS.space.xl; width: tabs.width - 2 * DS.space.xl; spacing: DS.space.m
                        Repeater {
                            model: root.page.problems
                            Advice {
                                required property var modelData
                                text: modelData.text; tone: modelData.quiet ? "quiet" : "warn"; symbol: modelData.quiet ? "arrow.down.circle" : "exclamationmark.triangle"
                                DSButton { visible: modelData.action === "cover"; text: "Cover it…"; onClicked: root.page.solve("cover") }
                                DSButton { visible: modelData.action === "ndi"; kind: "outline"; text: "Get NDI Tools…"; tip: "Opens ndi.video in your browser"; onClicked: root.page.solve("ndi") }
                            }
                        }
                        Loader { Layout.fillWidth: true; active: !!root.target.kind; source: ({ hardware: "HardwareTab.qml", colour: "ColourTab.qml", corners: "CornersTab.qml", alpha: "AlphaTab.qml" })[root.page.tab] }
                    }
                }
            }
        }
    }
    Ask { id: ask }
    Connections {
        target: root.page
        function onAskDelete(id, name) { ask.ask("Delete “" + name + "”?", "Looks lose their settings for this screen. This cannot be undone.", "Delete", () => root.page.remove(id)) }
    }
}
