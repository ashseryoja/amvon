#pragma once
#include "Bible.h"
#include "Core/Models.h"
#include "Interchange/DeckBuilder.h"

namespace amvon {

/// How verses become slides.
struct ScriptureOptions {
    enum class Reference { After, Before, Box, None };
    int versesPerSlide = 1;
    bool numbers = false, newLines = false;
    Reference reference = Reference::After;
    bool addsTranslation = false;
    /// Verses longer than this many letters are divided over several slides. 0 never divides.
    int longest = 260;
    QString firstBox = QStringLiteral("Original"), secondBox = QStringLiteral("Armenian");
    bool sideBySide = false;
    std::optional<ThemeReference> theme;
    /// A look of their own for verses, a slide with the boxes “Verse” and “Reference”, and whether it is used. Optional, so older settings stay readable.
    std::optional<QByteArray> look;
    std::optional<bool> usesLook;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("versesPerSlide", s.versesPerSlide); v("numbers", s.numbers); v("newLines", s.newLines); v("reference", s.reference); v("addsTranslation", s.addsTranslation); v("longest", s.longest);
        v("firstBox", s.firstBox); v("secondBox", s.secondBox); v("sideBySide", s.sideBySide); v("theme", s.theme); v("look", s.look); v("usesLook", s.usesLook);
    }
    bool operator==(const ScriptureOptions &) const = default;
};
QString title(ScriptureOptions::Reference r);

/// Verses put onto slides, before any styling.
struct ScriptureSlide {
    QString title;
    QStringList texts, references;
    bool operator==(const ScriptureSlide &) const = default;
};
/// The slides of a chapter and the verses on each of them.
struct ChapterSlides {
    /// A long verse takes several slides: `part` of `parts`.
    struct Place { int from = 0, to = 0, part = 1, parts = 1; bool operator==(const Place &) const = default; };
    QList<ScriptureSlide> slides;
    QList<Place> places;
    bool operator==(const ChapterSlides &) const = default;
};

namespace scripture {
/// How many times too high texts are for their place; up to 1 they fit.
using Excess = std::function<double(const QStringList &)>;
/// `excess`: for letters that must not get smaller. What does not fit then goes on the next slide, so no words are lost.
QList<ScriptureSlide> slides(const Passage &p, const Bible &first, const Bible *second, const ScriptureOptions &o, const Excess &excess = {});
/// Divides a text into parts of about the same length, at the end of a sentence or clause if there is one nearby.
QStringList divide(const QString &s, int n);
/// A whole chapter as slides, so that the screen can go on from any verse, by the keyboard as well as by a remote.
/// `from`…`to`: several verses asked for together stay together. One verse begins a slide of its own.
ChapterSlides chapter(int n, const QString &book, int from, int to, const Bible &first, const Bible *second, const ScriptureOptions &o, const Excess &excess = {});
struct Part { QString title; QList<ScriptureSlide> slides; };
/// A presentation with one group per passage.
/// `passage` and `bible`: what the words are. Named in the file, which marks them as Scripture here and in ProPresenter.
ProPresentation presentation(const QString &name, const QList<Part> &parts, const ScriptureOptions &o, const DeckBuilder &builder, const Passage *passage = nullptr, const Bible *bible = nullptr);
ProCue cue(const ScriptureSlide &s, const ScriptureOptions &o, const DeckBuilder &b);
}

} // namespace amvon

AMVON_NAMES(amvon::ScriptureOptions::Reference, {ScriptureOptions::Reference::After, "after"}, {ScriptureOptions::Reference::Before, "before"}, {ScriptureOptions::Reference::Box, "box"}, {ScriptureOptions::Reference::None, "none"})
