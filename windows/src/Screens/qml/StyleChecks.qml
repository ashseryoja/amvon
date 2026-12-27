import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// Says in time what the common style hides: boxes off the screen, and words that do not fit.
ColumnLayout {
    id: root
    readonly property var page: Setup.looks
    spacing: DS.space.s
    SectionLabel { visible: root.page.checks.count > 0; text: root.page.checksTitle }
    Repeater {
        model: root.page.checks
        Advice {
            id: line
            required property var row
            text: row.text; symbol: row.symbol; tone: row.tone
            DSButton { id: show; visible: line.row.canShow; text: "Show"; onClicked: { list.model = root.page.overflows(line.row.screen); pop.open() } Popover { id: pop; above: true; padding: 0; contentItem: OverflowList { id: list } } }
            DSButton { visible: line.row.canShrink; kind: "outline"; text: "Shrink to fit…"; onClicked: ask.ask("Let this theme make long text smaller?", "Text that is too tall becomes smaller until it fits. This changes the theme slide for every song. A copy of the theme goes to Backups first.", "Shrink to fit", () => root.page.shrink(line.row.screen), false) }
        }
    }
    Ask { id: ask }
    Modal {
        id: failure
        property string detail
        width: 380
        Text { x: DS.space.xxl; width: failure.width - 2 * DS.space.xxl; text: failure.detail; font: DS.body; color: DS.ink3; wrapMode: Text.Wrap }
        footer: DSButton { kind: "primary"; text: "OK"; focus: true; onClicked: failure.close() }
    }
    Connections { target: root.page; function onFailed(title, text) { failure.title = title; failure.detail = text; failure.open() } }
}
