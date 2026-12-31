import Amvon.Design
import Amvon.Interchange

/// Where new presentations go.
Choice { look: "pill"; symbol: "books.vertical"; label: "Library for the new presentation"; items: Interchange.libraries; value: Interchange.library; text: Interchange.library; onPicked: v => Interchange.set("library", v) }
