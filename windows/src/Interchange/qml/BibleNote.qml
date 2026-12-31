import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Interchange

/// One line beside the fields: what is wrong, a better place, or what was just done.
Item {
    id: root
    readonly property string kind: Bible.fields.trouble ? "trouble" : Bible.fields.hint ? "hint" : Bible.problem ? "problem" : Bible.copied > 0 ? "copied" : Bible.saved ? "saved" : ""
    readonly property string words: kind === "trouble" ? Bible.fields.trouble : kind === "hint" ? Bible.fields.hint : kind === "problem" ? Bible.problem : kind === "copied" ? "Copied " + Bible.copied + (Bible.copied === 1 ? " slide" : " slides") + ". Paste into a song with " + Fonts.main + "V" : kind === "saved" ? "Saved in “" + Interchange.library + "”" : ""
    readonly property string action: kind === "hint" ? "Go there" : kind === "copied" ? "To songs" : kind === "saved" ? "Open" : ""
    function act() { if (kind === "hint") Bible.fields.useHint(); else if (kind === "copied") App.ui.mode = "show"; else if (kind === "saved") Bible.openSaved() }
    RowLayout {
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
        spacing: DS.space.s
        Text { Layout.fillWidth: root.action === "" || implicitWidth > root.width - link.implicitWidth - 2 * DS.space.s; text: root.words; font: DS.small; color: root.kind === "trouble" || root.kind === "problem" ? DS.warn : DS.ink3; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; Accessible.role: Accessible.AlertMessage; Accessible.name: text }
        Text {
            id: link
            visible: root.action !== ""
            text: root.action; font.family: DS.small.family; font.pixelSize: DS.small.pixelSize; font.underline: true; color: DS.ink
            Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: root.act()
            TapHandler { onTapped: root.act() }
            HoverHandler { id: over; cursorShape: Qt.PointingHandCursor }
            Tip { text: root.kind === "hint" ? "Open that psalm" : ""; key: Interchange.keys("Alt+Return"); shown: over.hovered }
        }
        Item { Layout.fillWidth: root.action !== "" }
    }
}
