import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.ShowUI

/// The main view: slides of the open presentation, ready to be shown.
FocusScope {
    id: root
    Component.onCompleted: if (Window.window) Show.setWindow(Window.window)
    Window.onWindowChanged: if (Window.window) Show.setWindow(Window.window)
    ColumnLayout {
        anchors.fill: parent
        visible: Show.isOpen
        spacing: 0
        ShowHeader { Layout.fillWidth: true }
        ProblemBar { Layout.fillWidth: true }
        Hairline { visible: Show.arrangements.isOpen }
        Loader { Layout.fillWidth: true; active: Show.arrangements.isOpen; visible: active; sourceComponent: ArrangementEditor {} }
        Hairline {}
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            SlideBoard { anchors.fill: parent; focus: true; visible: Show.slides.count > 0 }
            EmptyState {
                anchors.fill: parent; visible: Show.isOpen && Show.slides.count === 0
                symbol: "rectangle.dashed"; title: "No slides"; hint: Show.arrangements.isArranged ? "This arrangement has no groups yet." : "Add the first slide."
                DSButton { kind: "primary"; text: Show.arrangements.isArranged ? "Edit arrangement" : "Add slide"; onClicked: { if (Show.arrangements.isArranged) Show.arrangements.isOpen = true; else Show.order.addSlide() } }
            }
        }
        Hairline {}
        ShowFooter { Layout.fillWidth: true }
    }
    Loader {
        anchors.fill: parent; active: !Show.isOpen
        sourceComponent: Show.library.isEmpty && Show.offersImport() ? welcome : nothing
    }
    Component {
        id: welcome
        EmptyState {
            symbol: "square.and.arrow.down"; title: "Welcome to Amvon"; hint: "Bring over your songs, themes and screens. ProPresenter keeps its own copy."
            DSButton { kind: "primary"; text: "Import from ProPresenter"; onClicked: Show.importLibrary() }
            DSButton { kind: "outline"; text: "New presentation"; onClicked: Show.library.libraries.newPresentation() }
        }
    }
    Component {
        id: nothing
        EmptyState {
            symbol: "rectangle.on.rectangle"; title: "Nothing open"; hint: "Choose a presentation on the left, or start a new one."
            DSButton { kind: "primary"; text: "New presentation"; onClicked: Show.library.libraries.newPresentation() }
            DSButton { kind: "outline"; text: "Search"; onClicked: Show.library.focusSearch() }
        }
    }
}
