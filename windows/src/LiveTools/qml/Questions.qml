import QtQuick
import Amvon.Core
import Amvon.Design
import Amvon.LiveTools

/// Questions a page of this module may have to ask.
Item {
    id: root
    function remove(section, key) { ask.ask("Delete “" + Tools.name(section, key) + "”?", Tools.warning(section, key), "Delete", () => Tools.remove(section, key)) }
    function name(question, value, action, then) { words.active = true; words.item.ask(question, value, action, then) }
    function copySlide() { sheet.active = true; sheet.item.start() }
    function picture(then) { App.choose({ title: "Choose a picture", kinds: ["image"] }, urls => then(urls[0])) }
    function media(audio, then) { App.choose({ title: audio ? "Choose a sound" : "Choose a picture or video", kinds: audio ? ["audio"] : ["image", "video"] }, urls => then(urls[0])) }
    Ask { id: ask }
    Loader { id: words; active: false; sourceComponent: NameAsk {} }
    Loader { id: sheet; active: false; sourceComponent: SlideCopySheet {} }
}
