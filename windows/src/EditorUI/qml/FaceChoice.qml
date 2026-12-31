/// The face within the family: Regular, Bold, Condensed…
SheetChoice {
    readonly property var faces: sheet.now.faces || []
    label: "Style"; key: "face"
    items: faces
    enabled: faces.length > 0 && sheet.now.fontMissing !== true
}
