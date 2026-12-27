import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// Words that can be marked and copied, but not changed.
TextEdit {
    readOnly: true; selectByMouse: true; activeFocusOnTab: false
    textFormat: TextEdit.PlainText
    selectionColor: "#ffffff"; selectedTextColor: "#000000"
    Accessible.role: Accessible.StaticText; Accessible.name: text
    HoverHandler { cursorShape: Qt.IBeamCursor }
}
