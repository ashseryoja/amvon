import QtQuick
import QtQuick.Controls.Basic

/// Shows what is chosen, with a small arrow, and opens something to choose from: a `menu`, a list of `entries` made when it opens (see `ListMenu`), or whatever `onOpening` shows.
/// `MenuButton { label: "Shape"; text: page.shape; entries: () => page.shapes(); onChosen: id => page.setShape(id) }`. For a list of values there is `Choice`.
AbstractButton {
    id: root
    /// "field" fills the room it gets and stands in columns of fields; "pill" is as wide as its words and stands in bars; "small" in low bars; "icon" is only the symbol.
    property string look: "field"
    /// Its name for the tip and for screen readers.
    property string label
    property string tip: label
    property string symbol
    /// What it says while nothing is chosen.
    property string placeholder: "Choose…"
    property bool warns: false
    /// A state behind an icon: it is on.
    property bool active: false
    property real size: look === "small" ? 28 : DS.height.control
    property bool isOpen: menu ? menu.visible : list.item ? list.item.visible : false
    /// The widest a pill may get.
    property real most: 220
    property Menu menu: null
    property var entries: null
    signal chosen(var id)
    /// For what is no menu.
    signal opening()
    readonly property bool isField: look === "field"
    function show() {
        if (entries) { list.active = true; list.item.show(entries(), root) }
        else if (menu) { menu.minimumWidth = Math.max(180, width); menu.popup(root, 0, height + 4) }
        else opening()
    }
    implicitHeight: size
    implicitWidth: isField ? 150 : look === "icon" ? implicitHeight : Math.min(most, Math.ceil(words.implicitWidth) + (symbol ? 13 + DS.space.s : 0) + (text || !symbol ? DS.space.s : 0) + 10 + 2 * inset)
    readonly property real inset: isField ? DS.space.m : look === "small" ? 10 : DS.space.l
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ComboBox
    Accessible.name: label || text
    Accessible.description: label ? text : ""
    onClicked: show()
    Keys.onDownPressed: show()
    contentItem: Item {
        Symbol { id: mark; visible: root.symbol !== ""; x: root.look === "icon" ? Math.round((parent.width - width) / 2) : root.inset; anchors.verticalCenter: parent.verticalCenter; name: root.symbol; size: root.look === "icon" ? Math.round(root.height * 0.54) : 13; color: root.look !== "icon" ? DS.ink3 : root.active ? DS.bg : root.hovered || root.isOpen ? DS.ink : DS.ink2 }
        Text {
            id: words
            visible: root.look !== "icon" && text !== ""
            anchors { left: parent.left; leftMargin: root.inset + (mark.visible ? 13 + DS.space.s : 0); right: arrow.left; rightMargin: DS.space.xs; verticalCenter: parent.verticalCenter }
            text: root.text || (root.symbol && !root.isField ? "" : root.placeholder); font: root.isField ? DS.body : DS.small
            color: root.warns ? DS.warn : root.text ? DS.ink : DS.ink4; elide: Text.ElideMiddle
        }
        Symbol { id: arrow; visible: root.look !== "icon"; anchors { right: parent.right; rightMargin: root.isField ? 6 : root.inset; verticalCenter: parent.verticalCenter } name: root.isField ? "chevron.up.chevron.down" : "chevron.down"; size: root.isField ? 13 : 10; color: DS.ink3 }
    }
    background: Rectangle {
        radius: root.isField ? DS.radius.s : height / 2
        color: root.look === "icon" ? root.active ? DS.ink : root.hovered || root.down || root.isOpen ? DS.pressed : "transparent" : root.isField ? root.hovered ? DS.hover : DS.well : root.down || root.isOpen ? DS.pressed : DS.raised
        border.color: root.visualFocus || root.isOpen && root.isField ? DS.line3 : root.isField ? DS.line : "transparent"
        Rectangle { visible: !root.isField && root.look !== "icon" && root.hovered && !root.isOpen; anchors.fill: parent; radius: parent.radius; color: DS.hover }
    }
    Tip { text: root.tip; shown: root.hovered && !root.isOpen && !root.down }
    Loader { id: list; active: false; sourceComponent: ListMenu { onChosen: id => root.chosen(id) } }
}
