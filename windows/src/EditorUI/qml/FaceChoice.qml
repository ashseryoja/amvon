import Amvon.Design

/// The face within the family: Regular, Bold, Condensed…
Choice {
    label: "Style"
    key: "face"
    readonly property var faces: sheet.now.faces || []
    options: faces.map(f => [f.value, f.title])
    enabled: faces.length > 0 && sheet.now.fontMissing !== true
}
