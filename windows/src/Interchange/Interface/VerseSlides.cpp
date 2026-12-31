#include "VerseSlides.h"
#include "BibleLook.h"
#include "BibleModel.h"
#include <algorithm>

namespace amvon {

const Bible &VerseSlides::first() const { return page->first()->bible; }
const Bible *VerseSlides::second() const { return page->second() ? &page->second()->bible : nullptr; }
Bible::Chapter VerseSlides::verses(const BiblePlace &p) const
{
    Bible::Chapter l;
    if (page->first()) for (const auto &v : first().chapter(p)) if (p.holds(v.number)) l.append(v);
    return l;
}
int VerseSlides::Deck::slide(int verse, bool atEnd) const
{
    int at = -1;
    for (int i = 0; i < places.size(); ++i) if (places[i].from <= verse && verse <= places[i].to) { at = i; if (!atEnd) break; }
    return at;
}

// MARK: How
/// With a look of its own the reference always has a box.
ScriptureOptions VerseSlides::options() const
{
    auto o = page->options();
    o.look.reset(); o.usesLook.reset();
    if (page->look->used() && o.reference != ScriptureOptions::Reference::None) o.reference = ScriptureOptions::Reference::Box;
    return o;
}
ScriptureOptions VerseSlides::joining(const BiblePlace &p) const { auto o = options(); o.versesPerSlide = qMax(o.versesPerSlide, int(verses(p).size())); return o; }
VerseSlides::Key VerseSlides::key() const
{
    const auto l = page->look->used();
    return {page->first() ? page->first()->info.fingerprint : QString(), page->second() ? page->second()->info.fingerprint : QString(), options(), page->look->isOwn() ? std::nullopt : page->model->themeSlide(page->options().theme), l ? std::optional<ProSize>(l->size()) : std::nullopt, scripturelook::room(l)};
}
/// With letters that must not get smaller, long verses take as many slides as they need. A box too low for a single line helps nobody, so then nothing is divided.
scripture::Excess VerseSlides::excess() const
{
    const auto l = page->look->used();
    if (!l) return {};
    const auto e = theming::excess(*l, page->options().sideBySide);
    return e && e({QStringLiteral("A")}) <= 1 ? e : scripture::Excess();
}
DeckBuilder VerseSlides::builder() const { DeckBuilder b(page->model->themeSlide(page->options().theme), page->model->ws().groupColors.items()); b.setLook(page->look->used()); return b; }
/// The screens put the look on by themselves, so a chapter is ready sooner without it, and a change of the look leaves it as it is.
DeckBuilder VerseSlides::airBuilder() const
{
    const auto l = page->look->used();
    if (!l) return builder();
    DeckBuilder b({}, page->model->ws().groupColors.items());
    b.size = l->size();
    return b;
}

// MARK: For the screen
/// Verses asked for together fill a slide of their own. Otherwise slides take as many as the options say.
std::optional<std::pair<int, int>> VerseSlides::together(const BiblePlace &p) const
{
    const auto n = verses(p).size();
    if (n < 2 || n == page->options().versesPerSlide) return {};
    return std::pair{p.from, p.to};
}
VerseSlides::Deck VerseSlides::deck(const BiblePlace &p)
{
    const Key k = key();
    const auto t = together(p);
    for (qsizetype i = 0; i < decks.size(); ++i) {
        const auto &d = decks[i];
        if (!d.document || d.key != k || d.book != p.book || d.chapter != p.chapter || d.together != t) continue;
        if (!std::any_of(d.places.begin(), d.places.end(), [&](const auto &x) { return x.part == 1 && x.from == p.from; })) continue;
        decks.move(i, 0);
        return decks.first();
    }
    const auto *b = page->first() ? first().book(p.book) : nullptr;
    if (!b) throw Failure(Failure::Kind::Missing, p.book);
    const auto c = scripture::chapter(p.chapter, p.book, t ? t->first : p.from, t ? t->second : p.from, first(), second(), k.options, excess());
    const QString name = b->name + u' ' + QString::number(p.chapter);
    const Passage whole{p.book, {Passage::Range::chapter(p.chapter)}};
    const auto made = scripture::presentation(name, {{name, c.slides}}, k.options, airBuilder(), &whole, &first());
    QString error;
    auto *document = passages::open(made, *page->model->context, &error);
    if (!document) throw Failure(Failure::Kind::Disk, error);
    Deck d{k, p.book, p.chapter, t, document, c.slides, c.places, {}};
    for (const auto &x : made.cues) d.ids.append(x.id());
    decks.prepend(d);
    if (decks.size() > 6) decks.resize(6);
    return d;
}
std::optional<std::pair<VerseSlides::Deck, int>> VerseSlides::again(const BiblePlace &p, int part)
{
    try {
        const auto d = deck(p);
        for (int i = 0; i < d.places.size(); ++i) if (d.places[i].from == p.from && d.places[i].to == p.to && d.places[i].part == part) return std::pair{d, i};
        if (const int i = d.slide(p.from); i >= 0) return std::pair{d, i};
    } catch (const Failure &) {}
    return {};
}

// MARK: For everything else
std::optional<VerseSlides::Sample> VerseSlides::sample(const BiblePlace &p) const
{
    if (!page->first()) return {};
    const auto o = joining(p);
    const auto all = slides(p, o);
    if (all.isEmpty()) return {};
    auto d = builder(); d.fits = true;
    const auto slide = scripture::cue(all.first(), o, d).slide();
    if (!slide) return {};
    const auto *model = page->model;
    return Sample{page->look->used() ? *slide : theming::fit(model->themeSlide(model->lookTheme()), *slide), int(all.size())};
}
ProPresentation VerseSlides::presentation(const BiblePlace &p) const
{
    const QString t = first().title(p);
    const auto passage = p.passage();
    return scripture::presentation(t, {{t, slides(p, options())}}, options(), builder(), &passage, &first());
}
std::optional<VerseSlides::Clip> VerseSlides::clip(const QList<BiblePlace> &places, bool isOne) const
{
    if (!page->first() || places.isEmpty()) return {};
    QList<ProCue> cues;
    QStringList words;
    auto d = builder(); d.fits = true;
    for (const auto &p : places) {
        const auto o = isOne ? joining(p) : options();
        for (const auto &x : slides(p, o)) {
            auto c = scripture::cue(x, o, d);
            c.setScripture(true);
            if (!x.title.isEmpty()) c.setLabel(ProLabel{x.title, {}});
            cues.append(c);
        }
        QStringList texts;
        for (const auto &v : verses(p)) texts.append(v.text);
        words.append(texts.join(u' ') + u'\n' + first().title(p));
    }
    const auto clip = SlideClip::of(cues, places.size() == 1 ? first().title(places[0]) : QStringLiteral("Bible"));
    if (!clip) return {};
    return Clip{*clip, words.join(QStringLiteral("\n\n"))};
}

} // namespace amvon
