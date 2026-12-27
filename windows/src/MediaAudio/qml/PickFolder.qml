import QtQuick.Dialogs

FolderDialog {
    required property var request
    title: request.title
    onAccepted: request.take([selectedFolder])
    onRejected: request.take([])
}
