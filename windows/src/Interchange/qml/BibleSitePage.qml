import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// Takes a text from a website, or compares one with it. Nothing changes until the user confirms.
Item {
    id: root
    readonly property var site: Bible.site
    readonly property bool isNew: site.target === ""
    focus: true
    Component.onCompleted: forceActiveFocus()
    Keys.onEscapePressed: site.step === 1 && isNew ? site.cancel() : site.close()
    Keys.onReturnPressed: main()
    Keys.onEnterPressed: main()
    function main() { if (site.step === 0) site.load(); else if (site.step === 2 && site.differences === 0 && !isNew) site.close(); else if (site.step === 2 && isNew) site.confirm() }
    Loader { anchors.fill: parent; active: root.site.step === 0; sourceComponent: address }
    Loader { anchors.fill: parent; active: root.site.step === 1; sourceComponent: ProgressPane { text: root.site.progress; part: root.site.part; count: root.site.count; onStopped: root.isNew ? root.site.cancel() : root.site.close() } }
    Loader { anchors.fill: parent; active: root.site.step === 2; sourceComponent: compared }
    Component {
        id: address
        EmptyState {
            symbol: "globe"; title: root.isNew ? "Get a Bible from a website" : "“" + root.site.target + "” was not compared"
            hint: root.site.problem || "Amvon reads the text and shows it to you before adding it."
            ColumnLayout {
                spacing: DS.space.l
                TextBox { id: field; visible: root.isNew; Layout.preferredWidth: 320; placeholderText: "Address"; Accessible.name: "Website address"; Component.onCompleted: { text = Interchange.options.bibleSite || ""; if (visible) forceActiveFocus() } onTextEdited: Interchange.set("bibleSite", text) }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter; spacing: DS.space.m
                    DSButton { text: "Cancel"; kind: "outline"; key: "Esc"; onClicked: root.site.close() }
                    DSButton { text: root.isNew ? "Get text" : "Try again"; kind: "primary"; enabled: !root.isNew || field.text.trim() !== ""; onClicked: root.site.load() }
                }
            }
        }
    }
    Component {
        id: compared
        ColumnLayout {
            spacing: 0
            Component.onCompleted: root.forceActiveFocus()
            readonly property int n: root.site.differences
            PanelHeader { title: root.site.name; detail: root.site.size }
            EmptyState { visible: parent.n === 0; Layout.fillWidth: true; Layout.fillHeight: true; symbol: "checkmark"; title: root.isNew ? "The text is complete" : "Nothing has changed"; hint: root.isNew ? "Readers have not corrected anything on the website." : "Your text is the same as on the website." }
            Text { visible: parent.n > 0; Layout.fillWidth: true; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl; Layout.bottomMargin: DS.space.m; text: root.site.summary; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
            Hairline { visible: parent.n > 0 }
            ListView {
                id: list
                visible: parent.n > 0; Layout.fillWidth: true; Layout.fillHeight: true
                topMargin: DS.space.xl; bottomMargin: DS.space.xl; leftMargin: DS.space.xl; rightMargin: DS.space.xl
                spacing: DS.space.xl; clip: true; boundsBehavior: Flickable.StopAtBounds
                model: root.site.rows
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: list }
                delegate: ColumnLayout {
                    id: change
                    required property var modelData
                    width: Math.min(760, list.width - 2 * DS.space.xl); spacing: DS.space.s
                    SectionLabel { text: change.modelData.title }
                    component Line: RowLayout {
                        id: line
                        property string name
                        property var parts
                        function safe(t) { return t.replace(/&/g, "&amp;").replace(/</g, "&lt;") }
                        Layout.fillWidth: true; spacing: DS.space.l
                        Text { Layout.preferredWidth: 80; Layout.alignment: Qt.AlignTop; text: line.name; font: DS.small; color: DS.ink4 }
                        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.StyledText; font: DS.small; color: line.parts.length ? DS.ink3 : DS.warn; text: line.parts.length ? line.safe(line.parts[0]) + "<font color=\"#ffffff\">" + line.safe(line.parts[1]) + "</font>" + line.safe(line.parts[2]) : "No such verse" }
                    }
                    Line { name: root.isNew ? "Published" : "Yours"; parts: change.modelData.before }
                    Line { name: root.isNew ? "Corrected" : "Website"; parts: change.modelData.after }
                }
            }
            Footer {
                id: foot
                readonly property int n: parent.n
                Text { visible: text !== ""; text: root.site.ignored; font: DS.small; color: DS.ink3 }
                Item { Layout.fillWidth: true }
                DSButton { visible: root.isNew || foot.n > 0; text: "Cancel"; kind: "outline"; key: "Esc"; onClicked: root.site.close() }
                DSButton { visible: root.isNew || foot.n > 0; text: root.isNew ? "Add" : "Replace " + Interchange.counted(foot.n); kind: "primary"; enabled: !root.site.saving; tip: root.isNew ? "Add this text to your Bibles" : "Take the text of the website. The old one goes to the Recycle Bin"; onClicked: root.site.confirm() }
                DSButton { visible: !root.isNew && foot.n === 0; text: "Done"; kind: "primary"; onClicked: root.site.close() }
            }
        }
    }
}
