import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// What something is doing right now, in one line. `tone`: off, busy, good, problem.
RowLayout {
    id: root
    property string text
    property string tone: "off"
    /// As the pages give it: {tone, text}.
    property var words
    readonly property string shownTone: words ? words.tone : tone
    visible: line.text !== ""
    Layout.fillWidth: true
    spacing: DS.space.m
    Rectangle { Layout.alignment: Qt.AlignTop; Layout.topMargin: Math.round((metrics.height - 7) / 2) + 1; implicitWidth: 7; implicitHeight: 7; radius: 3.5; color: root.shownTone === "good" ? DS.good : root.shownTone === "problem" ? DS.bad : root.shownTone === "busy" ? DS.warn : DS.ink4 }
    Text { id: line; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth) + 1; text: root.words ? root.words.text : root.text; font: DS.small; color: root.shownTone === "problem" ? DS.bad : DS.ink2; wrapMode: Text.Wrap }
    Item { Layout.fillWidth: true }
    FontMetrics { id: metrics; font: DS.small }
}
