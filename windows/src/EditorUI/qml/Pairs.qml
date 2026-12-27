import QtQuick.Layouts
import Amvon.Design

/// Fields two by two, equally wide.
GridLayout {
    Layout.fillWidth: true
    columns: 2; columnSpacing: DS.space.s; rowSpacing: DS.space.s
    uniformCellWidths: true
}
