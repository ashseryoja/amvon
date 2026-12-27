import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// Small questions over the main window, and files to choose.
Item {
    id: root
    Connections {
        target: Show
        function onSheetChanged() {
            const s = Show.sheet, kind = s.kind || ""
            // One question can follow another at once: the new one replaces the old.
            if (host.item) host.item.done()
            host.sourceComponent = null
            if (kind) { host.sheet = s; host.sourceComponent = { name: namePart, confirm: confirmPart, advance: advancePart, hotKey: keyPart, new: newPart, pick: pickPart }[kind]; host.item.start() }
        }
        function onFilesWanted(wish) {
            const d = wish.folder ? folder : files
            d.title = wish.title; d.acceptLabel = wish.button
            if (!wish.folder) { files.nameFilters = wish.filters; files.fileMode = wish.several ? FileDialog.OpenFiles : FileDialog.OpenFile }
            d.open()
        }
    }
    FileDialog { id: files; onAccepted: Show.filesChosen(selectedFiles) }
    FolderDialog { id: folder; onAccepted: Show.filesChosen([selectedFolder]) }
    Loader { id: host; property var sheet: ({}) }

    component Sheet: Question {
        /// Closes without an answer, because the model already has it.
        property bool isOver: false
        function done() { isOver = true; exit = null; close() }
        function start() { open() }
        onClosed: if (!isOver) Show.dismiss()
    }
    Component {
        id: namePart
        Sheet {
            heading: host.sheet.title; button: host.sheet.button; ready: field.text.trim() !== ""
            onAccepted: Show.answer(field.text)
            onOpened: { field.forceActiveFocus(); field.selectAll() }
            TextBox { id: field; Layout.fillWidth: true; placeholderText: "Name"; Accessible.name: "Name"; Component.onCompleted: text = host.sheet.text }
            Text { visible: text !== ""; Layout.fillWidth: true; text: host.sheet.hint || ""; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
        }
    }
    Component {
        id: confirmPart
        Sheet {
            heading: host.sheet.title; button: host.sheet.button; cancels: !host.sheet.isAlert; danger: host.sheet.isDanger
            onAccepted: Show.answer()
            Text { Layout.fillWidth: true; text: host.sheet.text; font: DS.small; color: DS.ink2; wrapMode: Text.Wrap }
        }
    }
    Component {
        id: advancePart
        Sheet {
            id: advance
            property bool all: false
            property int slides: 0
            property bool loop: false
            heading: "Auto-advance"; button: "Apply"
            // The number as it is typed counts, also when Return is pressed in the field.
            onAccepted: { seconds.finish(); Show.applyAdvance(seconds.value, all, loop, false) }
            Component.onCompleted: { const s = Show.advanceStart(); slides = s.count; all = s.count === 0; loop = s.loop; seconds.value = s.seconds }
            Segments { visible: advance.slides > 0; items: [{ value: false, title: advance.slides === 1 ? "This slide" : advance.slides + " slides" }, { value: true, title: "All slides" }]; value: advance.all; onPicked: v => advance.all = v }
            Field { title: advance.all ? "Every slide stays for" : "Next slide after"; NumberBox { id: seconds; Accessible.name: "Seconds"; from: 0.1; to: 86400; decimals: 1; unit: "s"; onChanged: v => value = v } }
            Toggle { Layout.fillWidth: true; text: "After the last slide, start again"; checked: advance.loop; onToggled: advance.loop = checked }
            DSButton { kind: "outline"; text: "Turn off"; onClicked: Show.applyAdvance(0, advance.all, false, true) }
        }
    }
    Component {
        id: keyPart
        Sheet {
            id: hot
            property string key: host.sheet.key || ""
            heading: host.sheet.title; button: "Set key"
            onAccepted: Show.answer(key)
            onOpened: box.forceActiveFocus()
            RowLayout {
                spacing: DS.space.l
                Rectangle {
                    id: box
                    implicitWidth: 64; implicitHeight: 64; radius: DS.radius.m; color: DS.raised; border.color: DS.line3; border.width: activeFocus ? 1 : 0
                    activeFocusOnTab: true
                    Accessible.role: Accessible.StaticText; Accessible.name: hot.key ? "Key " + hot.key : "No key"
                    // By the place of the key, so that another alphabet does not matter.
                    Keys.onPressed: e => { const k = Show.keyName(e.key, e.nativeScanCode, e.modifiers); if (k) { hot.key = k; e.accepted = true } }
                    Text { anchors.centerIn: parent; text: hot.key || "–"; font: DS.digits(34); color: DS.ink }
                }
                ColumnLayout {
                    spacing: DS.space.s
                    Text { text: "Press a letter or a digit"; font: DS.body; color: DS.ink2 }
                    DSButton { visible: hot.key !== ""; kind: "outline"; text: "Remove key"; onClicked: { hot.key = ""; box.forceActiveFocus() } }
                }
            }
        }
    }
    Component {
        id: newPart
        Sheet {
            id: fresh
            property string target: Show.library.targetPath
            property size size: Show.slideSize
            width: 440
            heading: "New presentation"; button: "Create"; ready: title.text.trim() !== "" && target !== ""
            onAccepted: { const n = title.text.trim(), t = target, s = size; Show.dismiss(); Show.library.create(n, t, s) }
            onOpened: title.forceActiveFocus()
            TextBox { id: title; Layout.fillWidth: true; placeholderText: "Name"; Accessible.name: "Name" }
            Field { title: "Library"; Select { implicitWidth: 180; items: Show.library.libraryNames.map(l => ({ value: l.path, title: l.name })); value: fresh.target; placeholder: "None"; onPicked: v => fresh.target = v } }
            Field { title: "Slide size"; SizePicker { size: fresh.size; onChanged: s => fresh.size = s } }
        }
    }
    // Finds presentations to put into a playlist. Stays open so that several can be added one after another.
    Component {
        id: pickPart
        Sheet {
            id: pick
            property var rows: []
            property var added: ({})
            readonly property int count: Object.keys(added).length
            width: 440; height: 480
            contentItem: ColumnLayout {
                spacing: DS.space.l
                Text { Layout.fillWidth: true; Layout.margins: DS.space.xxl; Layout.bottomMargin: 0; text: host.sheet.title; font: DS.display(15); color: DS.ink; elide: Text.ElideRight }
                TextBox { id: words; Layout.fillWidth: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; symbol: "magnifyingglass"; placeholderText: "Search songs and words"; Accessible.name: placeholderText; onTextEdited: Show.library.findForPick(text); onAccepted: if (pick.rows.length) found.add(0); Keys.onDownPressed: found.forceActiveFocus(Qt.TabFocusReason) }
                SideListView {
                    id: found
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l
                    topMargin: 0; bottomMargin: 0
                    model: pick.rows
                    function add(i) { const p = pick.rows[i].path; Show.library.addPicked(p); const a = Object.assign({}, pick.added); a[p] = true; pick.added = a }
                    onOpened: row => add(row)
                    delegate: SideRowItem {
                        id: row
                        required property int index
                        required property var modelData
                        readonly property bool isIn: !!pick.added[modelData.path]
                        width: ListView.view.width - 2 * DS.space.s; canDrag: false
                        Accessible.name: modelData.name
                        onClicked: found.add(index)
                        Text { width: parent.width - 24; anchors.verticalCenter: parent.verticalCenter; text: row.modelData.name; font: DS.body; color: DS.ink2; elide: Text.ElideRight }
                        Symbol { anchors { right: parent.right; verticalCenter: parent.verticalCenter } name: row.isIn ? "checkmark" : "plus"; size: 14; color: row.isIn ? DS.good : DS.ink3 }
                    }
                    Text { visible: found.count === 0 && words.text !== ""; anchors.centerIn: parent; text: Show.library.isIndexing ? "Reading songs" : "Nothing found"; font: DS.small; color: DS.ink3 }
                }
                RowLayout {
                    Layout.fillWidth: true; Layout.margins: DS.space.xxl; Layout.topMargin: 0
                    Text { Layout.fillWidth: true; text: pick.count ? pick.count + " added" : ""; font: DS.body; color: DS.ink3 }
                    DSButton { kind: "primary"; text: "Done"; onClicked: Show.dismiss() }
                }
            }
            onOpened: { words.forceActiveFocus(); Show.library.findForPick("") }
            Connections { target: Show.library; function onPicksFound(rows) { pick.rows = rows } }
        }
    }
}
