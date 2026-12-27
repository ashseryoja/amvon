import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Render

/// Slides of all themes; picking one gives it to `applied`, with whether the whole presentation is meant.
ColumnLayout {
    id: root
    property var scopes: ["This slide", "Whole presentation"]
    property bool everywhere: scopes.length < 2
    signal applied(var slide, bool everywhere)
    /// The window with the themes was opened instead.
    signal closed()
    spacing: 0
    ThemeShelf { id: shelf }
    onVisibleChanged: if (visible) shelf.reload()
    Component.onCompleted: shelf.reload()
    Segments { visible: root.scopes.length > 1; Layout.alignment: Qt.AlignHCenter; Layout.margins: DS.space.m; items: root.scopes.map((t, i) => ({ value: i === 1, title: t })); value: root.everywhere; onPicked: v => root.everywhere = v }
    Text { visible: root.scopes.length < 2; Layout.alignment: Qt.AlignHCenter; Layout.margins: DS.space.m; text: root.scopes[0]; font: DS.small; color: DS.ink3 }
    Item {
        implicitWidth: 316; implicitHeight: 372
        EmptyState {
            visible: shelf.themes.length === 0; anchors.fill: parent; symbol: "paintpalette"; title: "No themes yet"; hint: "A theme keeps fonts, places and colours for reuse."
            DSButton { kind: "outline"; text: "Open themes"; onClicked: { root.closed(); App.ui.openWindow("themes") } }
        }
        ColumnLayout {
            visible: shelf.themes.length > 0; anchors.fill: parent; spacing: 0
            ScrollColumn {
                Layout.fillWidth: true; Layout.fillHeight: true; spacing: DS.space.m
                Repeater {
                    model: shelf.themes
                    ColumnLayout {
                        id: theme
                        required property var modelData
                        spacing: DS.space.m
                        SectionLabel { text: theme.modelData.name }
                        GridLayout {
                            columns: 2; columnSpacing: DS.space.m; rowSpacing: DS.space.m; uniformCellWidths: true
                            Repeater {
                                model: theme.modelData.slides
                                AbstractButton {
                                    id: cell
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitWidth: 100; implicitHeight: width * modelData.ratio + 18
                                    focusPolicy: Qt.TabFocus
                                    Accessible.name: theme.modelData.name + ", " + modelData.name
                                    onClicked: root.applied(modelData.slide, root.everywhere)
                                    contentItem: Item {
                                        Card { id: card; width: parent.width; height: width * cell.modelData.ratio; selected: cell.hovered || cell.visualFocus; SlideThumbnail { anchors.fill: parent; radius: DS.radius.m; slide: cell.modelData.slide } }
                                        Text { anchors { top: card.bottom; topMargin: 3 } width: parent.width; text: cell.modelData.name; font: DS.caption; color: DS.ink2; elide: Text.ElideRight }
                                    }
                                }
                            }
                            Item { visible: theme.modelData.slides.length === 1; Layout.fillWidth: true }
                        }
                    }
                }
            }
            Hairline {}
            DSButton { Layout.alignment: Qt.AlignHCenter; Layout.margins: DS.space.xs; text: "Edit themes…"; onClicked: { root.closed(); App.ui.openWindow("themes") } }
        }
    }
}
