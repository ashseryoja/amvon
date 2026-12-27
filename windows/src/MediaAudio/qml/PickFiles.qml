import QtQuick.Dialogs

FileDialog {
    required property var request
    title: request.title; nameFilters: request.filters; fileMode: request.many ? FileDialog.OpenFiles : FileDialog.OpenFile
    onAccepted: request.take(selectedFiles)
    onRejected: request.take([])
}
