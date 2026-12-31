pragma Singleton
import QtQuick
import Amvon.MediaAudio

/// The keyboard of a list of files. Arrows move without playing, Return plays. What the list has no use for works as if it did not have the keyboard: Space shows the next slide, a letter the slide with that hot key.
QtObject {
    /// For every list with keys of its own, together with `takesKeys: activeFocus && !Media.passes`.
    function pass(e, view) { if (Media.passOn(view, e.key, e.modifiers, e.text, e.nativeScanCode, e.isAutoRepeat)) e.accepted = true }
    function typed(e, bin, view, columns, openMenu) {
        const extend = (e.modifiers & Qt.ShiftModifier) !== 0, main = (e.modifiers & Qt.ControlModifier) !== 0
        let by = 0
        if (e.key === Qt.Key_Left) by = -1
        else if (e.key === Qt.Key_Right) by = 1
        else if (e.key === Qt.Key_Up) by = -columns
        else if (e.key === Qt.Key_Down) by = columns
        else if (e.key === Qt.Key_Home) by = -view.count
        else if (e.key === Qt.Key_End) by = view.count
        if (by !== 0) { if (main || e.modifiers & Qt.AltModifier) return; view.positionViewAtIndex(bin.step(by, extend), 3); e.accepted = true; return }
        if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { if (main || e.modifiers & Qt.AltModifier) return; bin.playReached() }
        else if (e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) bin.removeSelection()
        else if (e.key === Qt.Key_Escape && bin.selection.length > 0) bin.clearSelection()
        else if (e.key === Qt.Key_Menu || (e.key === Qt.Key_F10 && extend)) { if (bin.reached) openMenu(bin.reached) }
        else switch (main ? Media.letter(e.key, e.modifiers, e.nativeScanCode) : "") {
        case "A": bin.selectAll(); break
        case "C": bin.copy(); break
        case "V": if (!bin.paste()) return; break
        default: pass(e, view); return
        }
        e.accepted = true
    }
}
