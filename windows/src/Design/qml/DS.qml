pragma Singleton
import QtQuick

// The app's visual language: black ground, quiet floating panels, hairlines instead of fills, white for the main action.
// Rules: docs/DESIGN.md. Use these names everywhere; no literal colours, radii or font sizes in features.
QtObject {
    id: ds
    function white(a) { return Qt.rgba(1, 1, 1, a) }
    // Ground and surfaces
    readonly property color bg: "#000000"
    readonly property color panel: Qt.rgba(0.045, 0.045, 0.045, 1)
    readonly property color popup: Qt.rgba(0.085, 0.085, 0.085, 1)
    readonly property color raised: white(0.07)
    readonly property color card: white(0.035)
    readonly property color well: white(0.03)
    readonly property color hover: white(0.06)
    readonly property color pressed: white(0.10)
    readonly property color selected: white(0.10)
    // Hairlines
    readonly property color line: white(0.08)
    readonly property color line2: white(0.16)
    readonly property color line3: white(0.40)
    /// Alignment lines over a slide. The one colour beside white: white is lost among words, outlines and light pictures.
    readonly property color guide: Qt.rgba(0.32, 0.72, 1, 1)
    // Ink is white at different strengths: main, text, secondary, hint. Hierarchy comes from strength, not from bold.
    readonly property color ink: "#ffffff"
    readonly property color ink2: white(0.80)
    readonly property color ink3: white(0.58)
    readonly property color ink4: white(0.34)
    // Colour has meaning. `live` is reserved for what the audience sees right now.
    readonly property color live: Qt.rgba(0.93, 0.13, 0.13, 1)
    readonly property color good: Qt.rgba(0.443, 0.816, 0.514, 1)
    readonly property color warn: Qt.rgba(0.91, 0.698, 0.353, 1)
    readonly property color bad: Qt.rgba(1, 0.478, 0.51, 1)

    readonly property QtObject space: QtObject { readonly property real xs: 4; readonly property real s: 6; readonly property real m: 8; readonly property real l: 12; readonly property real xl: 16; readonly property real xxl: 24 }
    readonly property QtObject radius: QtObject { readonly property real s: 8; readonly property real m: 10; readonly property real l: 18; readonly property real xl: 22 }
    readonly property QtObject height: QtObject { readonly property real chip: 22; readonly property real control: 30; readonly property real row: 32 }
    /// Calm motion. Zero while the system asks for less of it (Settings › Accessibility › Visual effects on Windows).
    readonly property int quick: Fonts.still ? 0 : 150
    readonly property int base: Fonts.still ? 0 : 280
    readonly property list<real> curve: [0.22, 1, 0.36, 1, 1, 1]

    /// Unbounded, for names of places: windows, panels, empty states. Never for controls.
    function display(size) { return Qt.font({ family: Fonts.display, pixelSize: size, weight: Font.Medium, letterSpacing: -0.2 }) }
    /// Interface text: Garet when it is installed, otherwise the font of Windows.
    function text(size, weight) { return Qt.font({ family: Fonts.text, pixelSize: size, weight: weight === undefined ? Font.Normal : weight }) }
    readonly property font title: text(14, Font.Medium)
    readonly property font body: text(13)
    readonly property font strong: text(13, Font.Medium)
    readonly property font small: text(12)
    readonly property font caption: text(11)
    /// The same with figures of one width, for values that are typed or change.
    function figures(size) { return Qt.font({ family: Fonts.text, pixelSize: size, features: { "tnum": 1 } }) }
    readonly property font bodyFigures: figures(13)
    readonly property font smallFigures: figures(12)
    readonly property font mono: Qt.font({ family: Fonts.mono, pixelSize: 12 })
    /// Clock faces and counters: digits keep their width.
    function digits(size) { return Qt.font({ family: Fonts.text, pixelSize: size, weight: Font.Light, features: { "tnum": 1 } }) }
}
