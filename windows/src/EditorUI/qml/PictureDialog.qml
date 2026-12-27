import QtQuick
import QtQuick.Dialogs

/// Asks for pictures and videos. `onChosen: urls => …`
Item {
    id: root
    property bool many: false
    signal chosen(var urls)
    function open() { dialog.open() }
    visible: false
    CanvasTools { id: tools }
    FileDialog { id: dialog; title: root.many ? "Add image or video" : "Choose an image or video"; fileMode: root.many ? FileDialog.OpenFiles : FileDialog.OpenFile; nameFilters: tools.filters; onAccepted: root.chosen(selectedFiles) }
}
