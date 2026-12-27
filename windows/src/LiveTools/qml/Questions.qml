import QtQuick
import QtQuick.Dialogs
import Amvon.Core
import Amvon.Design
import Amvon.LiveTools

/// Questions a page of this module may have to ask.
Item {
    id: root
    function remove(section, key) { ask.ask("Delete “" + Tools.name(section, key) + "”?", Tools.warning(section, key), "Delete", () => Tools.remove(section, key)) }
    function name(title, action, value, then) { words.active = true; words.item.ask(title, action, value, then) }
    function copySlide() { sheet.active = true; sheet.item.start() }
    function picture(then) { choose("Choose a picture", ["Pictures (" + images + ")", "All files (*)"], then) }
    function media(audio, then) { choose(audio ? "Choose a sound" : "Choose a picture or video", [audio ? "Sounds (" + sounds + ")" : "Pictures and videos (" + images + " " + videos + ")", "All files (*)"], then) }
    readonly property string images: "*.png *.jpg *.jpeg *.gif *.bmp *.tif *.tiff *.webp *.heic *.svg"
    readonly property string videos: "*.mp4 *.mov *.m4v *.mkv *.avi *.webm *.wmv *.mpg *.mpeg"
    readonly property string sounds: "*.mp3 *.m4a *.wav *.aac *.flac *.aif *.aiff *.ogg *.opus *.wma"
    function choose(title, filters, then) { files.active = true; files.then = then; files.item.title = title; files.item.nameFilters = filters; files.item.open() }
    Ask { id: ask }
    Loader { id: words; active: false; sourceComponent: TextAsk {} }
    Loader { id: sheet; active: false; sourceComponent: SlideCopySheet {} }
    Loader { id: files; property var then; active: false; sourceComponent: FileDialog { onAccepted: if (files.then) files.then(selectedFile) } }
}
