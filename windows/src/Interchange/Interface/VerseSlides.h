#pragma once
#include "Interchange/Bible/BiblePlace.h"
#include "Interchange/Bible/Scripture.h"
#include "Interchange/Bible/ScriptureLook.h"
#include <QPointer>

namespace amvon {

class BibleModel;
class PresentationDocument;

/// Makes slides of verses: from the texts that are open on the Bible page, with its options and its look.
class VerseSlides {
public:
    /// Everything that decides how slides turn out. Slides made with another key are out of date.
    struct Key {
        QString bible, second;
        ScriptureOptions options;
        std::optional<ProSlide> theme;
        std::optional<ProSize> size;
        std::optional<scripturelook::Room> room;
        bool operator==(const Key &) const = default;
        /// Whatever people chose is the same; only the look or the texts may be others.
        bool hasOptionsOf(const Key &k) const { return options == k.options && theme == k.theme; }
    };
    /// A chapter opened as a presentation.
    struct Deck {
        Key key;
        QString book;
        int chapter = 1;
        std::optional<std::pair<int, int>> together;
        QPointer<PresentationDocument> document;
        QList<ScriptureSlide> slides;
        QList<ChapterSlides::Place> places;
        QStringList ids;
        /// The slide a verse begins on, or the last one it takes; -1: none.
        int slide(int verse, bool atEnd = false) const;
        BiblePlace place(int slide) const { return {book, chapter, places[slide].from, places[slide].to}; }
    };
    explicit VerseSlides(const BibleModel *b) : page(b) {}

    Key key() const;
    /// The chapter as a presentation. Verses divided in the same way use the same one, so going through a chapter writes nothing. Throws `Failure`.
    Deck deck(const BiblePlace &p);
    /// A place that is on the screen, part `part` of it, on the slides as they are made now.
    std::optional<std::pair<Deck, int>> again(const BiblePlace &p, int part);

    struct Sample { ProSlide slide; int parts = 1; };
    /// The first slide of these verses as it will look, and how many they take.
    std::optional<Sample> sample(const BiblePlace &p) const;
    /// Verses as a presentation of their own, to prepare a sermon.
    ProPresentation presentation(const BiblePlace &p) const;
    struct Clip { SlideClip slides; QString words; };
    /// Slides in the look of verses for any presentation, and words for other programs. `isOne`: all verses together, as on the screen.
    std::optional<Clip> clip(const QList<BiblePlace> &places, bool isOne) const;
private:
    const Bible &first() const;
    const Bible *second() const;
    Bible::Chapter verses(const BiblePlace &p) const;
    ScriptureOptions options() const;
    /// The options with all verses of a place on one slide.
    ScriptureOptions joining(const BiblePlace &p) const;
    scripture::Excess excess() const;
    DeckBuilder builder() const;
    DeckBuilder airBuilder() const;
    std::optional<std::pair<int, int>> together(const BiblePlace &p) const;
    QList<ScriptureSlide> slides(const BiblePlace &p, const ScriptureOptions &o) const { return scripture::slides(p.passage(), first(), second(), o, excess()); }
    const BibleModel *const page;
    QList<Deck> decks;
};

} // namespace amvon
