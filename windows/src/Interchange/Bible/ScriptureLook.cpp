#include "ScriptureLook.h"
#include <cmath>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
ProRect whole(const ProRect &r) { return {std::round(r.x), std::round(r.y), std::round(r.width), std::round(r.height)}; }
constexpr scripturelook::Part parts[] = {scripturelook::Part::Verse, scripturelook::Part::Reference};
bool isOne(const ProElement &e, scripturelook::Part p) { return isTextBox(e) && e.name() == scripturelook::box(p); }
}

QString scripturelook::box(Part p) { return p == Part::Verse ? theming::verse : theming::reference; }
scripturelook::Frames scripturelook::frames(Place p, const ProSize &s)
{
    auto r = [&](double y, double h) { return whole({s.width * 0.0625, s.height * y, s.width * 0.875, s.height * h}); };
    switch (p) {
    case Place::Whole: return {r(0.08, 0.7), r(0.81, 0.11)};
    case Place::Upper: return {r(0.05, 0.3), r(0.36, 0.07)};
    case Place::Lower: return {r(0.58, 0.28), r(0.875, 0.075)};
    }
    return {};
}
ProSlide scripturelook::standard(const ProSize &size, const std::optional<ProSlide> &style)
{
    const Frames place = frames(Place::Whole, size);
    DeckBuilder b(style);
    b.fits = true;
    if (!style) b.size = size;
    ProSlide s = *b.cue({{theming::verse, u"Verse"_s, place.verse, 90 * b.size.height / 1080}}).slide();
    auto l = s.elements();
    qsizetype i = 0;
    while (i < l.size() && !isTextBox(l[i])) ++i;
    if (i == l.size()) return s;
    ProElement v = l[i], r = v;
    r.setId(newProID());
    v.setName(theming::verse);
    r.setName(theming::reference);
    setText(v, u"Verse"_s);
    setText(r, u"Reference"_s);
    if (!style) r.setFrame(place.reference);
    else {
        const ProRect f = v.frame();
        v.setFrame({f.x, f.y, f.width, std::round(f.height * 0.8)});
        r.setFrame({f.x, std::round(f.y + f.height * 0.83), f.width, std::round(f.height * 0.17)});
    }
    setSize(r, std::round(qMin(RichText::baseStyle(v).character.size * 0.55, r.frame().height * 0.7)));
    v.setFrame(whole(v.frame()));
    r.setFrame(whole(r.frame()));
    l[i] = v;
    l.insert(i + 1, r);
    s.setElements(l);
    return repaired(s);
}
ProSlide scripturelook::repaired(const ProSlide &slide)
{
    ProSlide s = slide;
    auto l = s.elements();
    for (const auto p : parts) {
        if (std::any_of(l.begin(), l.end(), [&](const ProElement &e) { return isOne(e, p); })) continue;
        const auto other = std::find_if(l.begin(), l.end(), [](const ProElement &e) { return isTextBox(e) && !isOne(e, Part::Verse) && !isOne(e, Part::Reference); });
        if (other != l.end()) { other->setName(box(p)); continue; }
        const Frames k = frames(Place::Whole, s.size());
        l.append(DeckBuilder().element({box(p), box(p), p == Part::Verse ? k.verse : k.reference, (p == Part::Verse ? 90 : 48) * s.size().height / 1080}));
    }
    for (auto &e : l) { if (!isTextBox(e)) e.raw.setInt(4, 1); else if (RichText::plain(e).isEmpty()) setText(e, u"Verse"_s); }
    s.setElements(l);
    s.setNotesRTF(std::nullopt);
    return s;
}
qsizetype scripturelook::index(Part p, const ProSlide &s) { const auto l = s.elements(); for (qsizetype i = 0; i < l.size(); ++i) if (isOne(l[i], p)) return i; return -1; }
std::optional<scripturelook::Room> scripturelook::room(const std::optional<ProSlide> &s)
{
    const qsizetype i = s ? index(Part::Verse, *s) : -1;
    if (i < 0) return std::nullopt;
    const ProElement e = s->elements()[i];
    const TextFit f(e);
    const auto least = f.least();
    if (!least) return std::nullopt;
    const TextStyle t = RichText::baseStyle(e);
    Room r{e.frame().width, e.frame().height, f.size, *least, t.character.kern, margins(e), t.character.font, t.paragraph, t.character.caps, e.lineTransform()};
    r.lines.alignment = ProElement::Alignment::Left;
    return r;
}

// MARK: Words
void scripturelook::setText(ProElement &e, const QString &s) { const TextStyle t = RichText::baseStyle(e); RichText(s, t).store(e, t); }
void scripturelook::change(ProElement &e, const std::function<void(TextStyle &)> &f) { TextStyle t = RichText::baseStyle(e); f(t); RichText(RichText::plain(e), t).store(e, t); }
void scripturelook::setFamily(ProElement &e, const QString &family)
{
    change(e, [&](TextStyle &t) {
        const bool bold = fontbook::isBold(t.character.font), italic = fontbook::isItalic(t.character.font);
        const auto faces = fontbook::faces(family);
        if (faces.isEmpty()) return;
        // The face with the same weight and slant, else the plainest one.
        QString best = fontbook::postScriptName(family);
        for (const auto &f : faces) if (f.name == best || best.isEmpty()) { best = f.name; break; }
        if (fontbook::familyOf(best).compare(family, Qt::CaseInsensitive)) best = faces.first().name;
        t.character.font = fontbook::withTraits(best, bold, italic);
    });
}
void scripturelook::setSize(ProElement &e, double size) { change(e, [&](TextStyle &t) { t.character.size = size; }); }
void scripturelook::setTraits(ProElement &e, std::optional<bool> bold, std::optional<bool> italic)
{
    change(e, [&](TextStyle &t) { t.character.font = fontbook::withTraits(t.character.font, bold.value_or(fontbook::isBold(t.character.font)), italic.value_or(fontbook::isItalic(t.character.font))); });
}
void scripturelook::setShadow(ProElement &e, bool on)
{
    if (const auto s = e.textShadow(); on && (s.opacity == 0 || (s.blur == 0 && s.offset == 0))) e.setTextShadow(ProShadow());
    e.setTextShadowEnabled(on);
}

} // namespace amvon
