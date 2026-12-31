import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Interchange

/// Main mode “Bible”. The fields stand over the lists they lead through: book, chapter, verse.
Item {
    id: root
    readonly property real books: 220
    readonly property real chapters: 92
    readonly property real side: 300
    Component.onCompleted: Bible.appear()
    Component.onDestruction: Bible.editsLook = false
    Loader { anchors.fill: parent; active: Bible.site.open; sourceComponent: BibleSitePage {} }
    EmptyState {
        anchors.fill: parent; visible: !Bible.site.open && !Bible.hasBibles
        symbol: "book.closed"; title: Bible.adding ? "Reading the text" : "No Bible yet"
        hint: Bible.problem || "Take the text from your website, or open a file: ProPresenter module, USFM, OSIS, Zefania XML or .spb."
        DSButton { text: "Get from website"; kind: "primary"; enabled: !Bible.adding; onClicked: Bible.site.start() }
        DSButton { text: "Open a file…"; kind: "outline"; enabled: !Bible.adding; onClicked: Bible.chooseFile() }
    }
    Loader { anchors.fill: parent; active: !Bible.site.open && Bible.hasBibles; sourceComponent: page }
    DropArea {
        anchors.fill: parent; keys: ["text/uri-list"]
        onDropped: d => { Bible.drop(d.urls); d.accept() }
        Rectangle { anchors.fill: parent; visible: parent.containsDrag; color: DS.hover; border.color: DS.line3; border.width: 2 }
    }
    Component {
        id: page
        ColumnLayout {
            spacing: 0
            Component.onCompleted: Bible.appear()
            Item {
                Layout.fillWidth: true; implicitHeight: fields.implicitHeight + 2 * DS.space.m
                MouseArea { anchors.fill: parent; onClicked: Bible.gather(false) }
                RowLayout {
                    id: fields
                    anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: DS.space.m }
                    spacing: 0
                    BibleField { Layout.preferredWidth: root.books - DS.space.m - DS.space.s; Layout.maximumWidth: Layout.preferredWidth; Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.s; entry: 0; name: "Book"; tip: "The name in any language. Armenian in Latin letters too: Saxmos or Saghmos" }
                    BibleField { Layout.preferredWidth: root.chapters - 2 * DS.space.s; Layout.maximumWidth: Layout.preferredWidth; Layout.leftMargin: DS.space.s; Layout.rightMargin: DS.space.s; entry: 1; name: "Chapter" }
                    RowLayout {
                        Layout.fillWidth: true; Layout.alignment: Qt.AlignBottom; Layout.leftMargin: DS.space.s; Layout.rightMargin: DS.space.m
                        spacing: DS.space.m
                        BibleField { Layout.preferredWidth: 92; Layout.maximumWidth: 92; entry: 2; name: "Verse" }
                        component Low: RowLayout { Layout.alignment: Qt.AlignBottom; Layout.preferredHeight: 36; spacing: 0 }
                        Low {
                            enabled: Bible.fields.trouble === "" && Bible.hasVerses
                            DSButton { visible: !Bible.gathering; text: "Show"; kind: "primary"; tip: "Put the chosen verse on the screen"; key: "↩"; onClicked: Bible.show() }
                            DSButton { visible: Bible.gathering; text: Bible.isPicked ? "Remove" : "Add"; kind: "outline"; tip: Bible.isPicked ? "Take this verse out of the gathered ones" : "Add this verse to the ones to copy"; key: "↩"; onClicked: Bible.pick() }
                        }
                        Low {
                            IconButton { symbol: "chevron.up"; label: "Previous verse"; key: "↑"; onClicked: Bible.go(-1) }
                            IconButton { symbol: "chevron.down"; label: "Next verse"; key: "↓"; onClicked: Bible.go(1) }
                        }
                        Low { DSButton { text: Bible.gathering ? "Cancel" : "Select"; symbol: Bible.gathering ? "xmark" : "checkmark.circle"; kind: "outline"; enabled: Bible.hasVerses; tip: Bible.gathering ? "Stop choosing (Esc, or a click on an empty place)" : "Choose several places and copy them as slides. " + Fonts.main + "click on a verse does the same"; key: Bible.gathering ? "" : Interchange.keys("Ctrl+Shift+A"); onClicked: Bible.gather(!Bible.gathering) } }
                        BibleNote { Layout.fillWidth: true; Layout.alignment: Qt.AlignBottom; Layout.preferredHeight: 36 }
                    }
                    ColumnLayout {
                        Layout.preferredWidth: root.side - 2 * DS.space.m; Layout.maximumWidth: Layout.preferredWidth; Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.m
                        spacing: 0
                        RowLayout {
                            spacing: 0
                            BibleField {
                                Layout.fillWidth: true; entry: 3; name: "Words in the text"; tip: ""; size: 13; placeholder: "Find (" + Fonts.main + "F)"
                                IconButton { parent: root.wordsField; visible: Bible.fields.searching; anchors { right: parent ? parent.right : undefined; rightMargin: 4; verticalCenter: parent ? parent.verticalCenter : undefined } symbol: "xmark.circle.fill"; label: "Close the results"; key: "Esc"; tint: DS.ink3; size: 26; onClicked: Bible.fields.cancelSearch() }
                                Component.onCompleted: root.wordsField = children[1]
                            }
                            IconButton {
                                id: options
                                Layout.alignment: Qt.AlignBottom; Layout.bottomMargin: 3; Layout.leftMargin: DS.space.s
                                symbol: "slider.horizontal.3"; label: "Slide options"; active: choices.visible
                                onClicked: choices.visible ? choices.close() : choices.open()
                                Popover { id: choices; padding: DS.space.l; closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent; contentItem: Loader { active: choices.visible; sourceComponent: BibleOptions { onLookWanted: { choices.close(); Bible.editsLook = true } } } }
                            }
                            BibleMore { Layout.alignment: Qt.AlignBottom; Layout.bottomMargin: 3 }
                        }
                    }
                }
            }
            Hairline {}
            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: true
                spacing: 0
                BibleBooks { Layout.preferredWidth: root.books; Layout.maximumWidth: root.books; Layout.fillHeight: true }
                Hairline { vertical: true }
                BibleChapters { Layout.preferredWidth: root.chapters - 1; Layout.maximumWidth: root.chapters - 1; Layout.fillHeight: true }
                Hairline { vertical: true }
                ColumnLayout {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    spacing: 0
                    BibleVerses { visible: !Bible.fields.searching; Layout.fillWidth: true; Layout.fillHeight: true }
                    BibleHits { visible: Bible.fields.searching; Layout.fillWidth: true; Layout.fillHeight: true }
                    BibleTray { visible: Bible.gathering; Layout.fillWidth: true }
                }
                Hairline { vertical: true }
                BibleAir { Layout.preferredWidth: root.side - 1; Layout.maximumWidth: root.side - 1; Layout.fillHeight: true }
            }
            BibleLookWindow {
                id: lookWindow
                room: Qt.size(root.width, root.height)
                Component.onCompleted: if (Bible.editsLook) Qt.callLater(open)
                readonly property Connections waits: Connections { target: Bible; function onEditsLookChanged() { if (Bible.editsLook) lookWindow.open(); else lookWindow.close() } }
            }
        }
    }
    property Item wordsField
}
