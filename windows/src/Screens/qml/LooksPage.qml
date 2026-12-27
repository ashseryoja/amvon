import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// The Look on air and the saved ones on the left; on the right what each audience screen shows.
RowLayout {
    id: root
    readonly property var page: Setup.looks
    readonly property var look: page.look
    spacing: 0
    Component.onCompleted: page.active = true
    Component.onDestruction: page.active = false
    ColumnLayout {
        Layout.preferredWidth: 240; Layout.minimumWidth: 240; Layout.maximumWidth: 240; Layout.fillHeight: true
        spacing: 0
        // What the screens follow at this moment. Changes made here are seen at once and stay out of the preset until they are saved.
        ListRow {
            id: live
            Layout.margins: DS.space.m
            text: "Live"; selected: !!root.look.isLive
            activeFocusOnTab: selected || activeFocus
            Accessible.role: Accessible.ListItem; Accessible.name: "Live: " + root.page.live.name + (root.page.live.edited ? ", changed" : ""); Accessible.selected: selected
            onClicked: { forceActiveFocus(); root.page.choose("") }
            Keys.onDownPressed: if (root.page.presets.count > 0) { root.page.choose(root.page.presets.at(0).id); presets.take() }
            Text { Layout.maximumWidth: 130; text: root.page.live.name + (root.page.live.edited ? " •" : ""); font: DS.small; color: DS.ink3; elide: Text.ElideRight; HoverHandler { id: over } Tip { text: root.page.live.edited ? "With changes that are not saved" : root.page.live.name; shown: over.hovered } }
            OnAirDot { visible: !!root.page.live.onAir }
        }
        Hairline {}
        SideList {
            id: presets
            Layout.fillWidth: true; Layout.fillHeight: true
            title: "Presets"; model: root.page.presets; rowMenu: "look"
            IconButton { symbol: "plus"; label: "New Look"; onClicked: root.page.create() }
            onPicked: id => root.page.choose(id)
            onRemoved: (id, name) => root.remove(id, name)
            onPassedTop: { root.page.choose(""); live.forceActiveFocus() }
            trailing: Symbol { visible: !!parent.row.live; name: "checkmark"; size: 13; color: DS.ink3; HoverHandler { id: over } Tip { text: "Live"; shown: over.hovered } }
        }
    }
    Hairline { vertical: true }
    ColumnLayout {
        Layout.fillWidth: true; Layout.fillHeight: true
        spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 56; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl
            spacing: DS.space.m
            NameBox { Layout.fillWidth: true; Layout.minimumWidth: 100; Layout.maximumWidth: implicitWidth; name: root.look.name || ""; onRenamed: t => root.page.rename(t) }
            Text { visible: !!root.look.edited; text: "Changed"; font: DS.small; color: DS.ink3 }
            Item { Layout.fillWidth: true }
            Toggle { id: identify; Layout.rightMargin: DS.space.xs; text: "Identify displays"; checked: Setup.identifying; implicitWidth: 166; onToggled: { Setup.identifying = checked; checked = Qt.binding(() => Setup.identifying) } Tip { text: "Shows a number on every display"; shown: identify.hovered } }
            DSButton { visible: !!root.look.canUndo; text: "Undo"; tip: "Back to the saved Look"; onClicked: root.page.undo() }
            DSButton { visible: !!root.look.isLive; kind: "primary"; text: "Save"; tip: "Keep the changes in “" + root.look.name + "”"; enabled: !!root.look.edited; onClicked: root.page.save() }
            DSButton { visible: !root.look.isLive; kind: "primary"; text: "Make live"; tip: "Show this Look on the screens"; onClicked: root.page.makeLive() }
            IconMenu { symbol: "ellipsis"; label: "More"; name: "lookMore" }
        }
        Hairline {}
        EmptyState {
            visible: root.page.columns.count === 0; Layout.fillWidth: true; Layout.fillHeight: true
            symbol: "display"; title: "No audience screens"; hint: "A Look says what each audience screen shows."
            DSButton { kind: "primary"; text: "Set up screens"; onClicked: Setup.section = "screens" }
        }
        ScrollColumn {
            visible: root.page.columns.count > 0; Layout.fillWidth: true; Layout.fillHeight: true
            inset: 0; spacing: DS.space.l
            LookMatrix { Layout.fillWidth: true; Layout.topMargin: DS.space.l }
            StyleChecks { Layout.fillWidth: true; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl; Layout.bottomMargin: DS.space.l }
        }
        Hairline { visible: root.page.columns.count > 0 }
        // How one Look turns into the next.
        RowLayout {
            visible: root.page.columns.count > 0
            Layout.fillWidth: true; Layout.preferredHeight: 52; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl
            spacing: DS.space.l
            Symbol { name: "square.on.square"; size: 17; color: DS.ink3 }
            Choice { implicitWidth: 190; label: "Change of Look"; name: "lookTransition"; current: root.look.transitionTitle || "" }
            SlimSlider { visible: !root.look.isCut; implicitWidth: 180; label: "Seconds"; from: 0; to: 5; value: Math.min(5, root.look.seconds || 0); onMoved: root.page.setSeconds(value) }
            Num { visible: !root.look.isCut; implicitWidth: 48; label: "Seconds"; from: 0; to: 10; decimals: 1; step: 0.1; value: root.look.seconds || 0; onChanged: v => root.page.setSeconds(v) }
            Text { visible: !root.look.isCut; text: "s"; font: DS.body; color: DS.ink3 }
            Item { Layout.fillWidth: true }
        }
    }
    function remove(id, name) { if (look.canDelete) ask.ask("Delete “" + name + "”?", "The screens keep what they show now. Slides and macros that use this Look will do nothing. This cannot be undone.", "Delete", () => root.page.remove(id)) }
    Ask { id: ask }
    Modal {
        id: naming
        width: 380; title: "Save as a new Look"
        function done() { const n = field.text.trim(); if (n !== "") { root.page.saveAs(n); close() } }
        onOpened: { field.forceActiveFocus(); field.selectAll() }
        TextBox { id: field; x: DS.space.xxl; width: naming.width - 2 * DS.space.xxl; placeholderText: "Name"; Accessible.name: "Name"; onAccepted: naming.done() }
        footer: [DSButton { kind: "primary"; text: "Save"; enabled: field.text.trim() !== ""; onClicked: naming.done() }, DSButton { kind: "outline"; text: "Cancel"; onClicked: naming.close() }]
    }
    Connections {
        target: root.page
        function onAskDelete(id, name) { root.remove(id, name) }
        function onAskName(suggestion) { field.text = suggestion; naming.open() }
    }
}
