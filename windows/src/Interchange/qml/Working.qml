import QtQuick
import Amvon.Interchange

/// Replaces a page while its task runs, and shows the report afterwards.
Loader {
    id: root
    required property string page
    required property Component content
    readonly property var job: Pages.job(page)
    anchors.fill: parent
    sourceComponent: job.running ? progress : job.hasReport ? report : content
    Component { id: progress; ProgressPane { text: root.job.text; part: root.job.part; count: root.job.count; onStopped: root.job.cancel() } }
    Component { id: report; ReportView { job: root.job } }
}
