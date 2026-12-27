import QtQuick
import Amvon.Core
import Amvon.Design
import Amvon.LiveTools

/// Ways to make a prop, the same in the panel and in the window.
DSMenu {
    id: root
    required property Questions questions
    function picture() { questions.picture(f => Tools.newPicture(f)) }
    DSMenuItem { text: "Text"; symbol: "textformat"; onTriggered: Tools.newText() }
    DSMenu {
        title: "Shape"; symbol: "square.on.circle"
        DSMenuItem { text: "Rectangle"; symbol: "rectangle"; onTriggered: Tools.newShape(0) }
        DSMenuItem { text: "Ellipse"; symbol: "circle"; onTriggered: Tools.newShape(1) }
        DSMenuItem { text: "Rounded rectangle"; symbol: "app"; onTriggered: Tools.newShape(2) }
    }
    DSMenuItem { text: "Picture…"; symbol: "photo"; onTriggered: root.picture() }
    DSMenuSeparator {}
    DSMenuItem { text: "From a slide…"; symbol: "rectangle.on.rectangle"; enabled: root.visible && Tools.openName() !== ""; onTriggered: root.questions.copySlide() }
}
