#include "BibleLook.h"
#include "BibleModel.h"
#include "Render/Fontbook.h"
#include <cmath>

using namespace Qt::StringLiterals;

namespace amvon {

BibleLook::BibleLook(BibleModel *b) : bible(b)
{
    const auto o = b->model->options().scripture;
    if (o.look) if (const auto m = WireMessage::parse(*o.look)) slide_ = ProSlide(*m);
    own = o.usesLook.value_or(false) && slide_;
    pause.setSingleShot(true); pause.setInterval(400);
    connect(&pause, &QTimer::timeout, this, [this] { store(); bible->refit(); });
    connect(b, &BibleModel::changed, this, [this] { kept.reset(); emit changed(); });
    publish(); // verses on the screens wear it from the start
}
BibleLook::~BibleLook() = default;
ProSize BibleLook::size() const { for (const auto &s : bible->model->ws().screens.items()) if (!s.isStage) return s.size; return {1920, 1080}; }
ProSlide BibleLook::standard() const { return scripturelook::standard(size(), bible->model->themeSlide(bible->model->lookTheme())); }
void BibleLook::publish() { bible->model->context->live()->setScriptureLook(used()); }
void BibleLook::store()
{
    pause.stop();
    bible->model->change([this](InterchangeSettings &s) { if (slide_) s.scripture.look = slide_->raw.encoded(); else s.scripture.look.reset(); s.scripture.usesLook = own; });
}
void BibleLook::use(bool on)
{
    if (on == own) return;
    if (on && !slide_) slide_ = standard();
    own = on; kept.reset();
    publish(); store(); bible->renew();
    emit changed();
}
void BibleLook::setPart(int p) { if (p == part_) return; part_ = p; emit changed(); }
void BibleLook::setTrial(int t) { if (t == trial_) return; trial_ = t; kept.reset(); emit changed(); }
bool BibleLook::hasReference() const { return bible->options().reference != ScriptureOptions::Reference::None; }
void BibleLook::setHasReference(bool v) { bible->changeOptions([v](auto &o) { o.reference = v ? ScriptureOptions::Reference::Box : ScriptureOptions::Reference::None; }); bible->renew(); }
bool BibleLook::addsTranslation() const { return bible->options().addsTranslation; }
void BibleLook::setAddsTranslation(bool v) { bible->changeOptions([v](auto &o) { o.addsTranslation = v; }); bible->renew(); }
void BibleLook::change(const ProSlide &s)
{
    if (slide_ && s == *slide_) return;
    slide_ = s; kept.reset();
    publish(); pause.start();
    emit changed();
}
void BibleLook::edit(Part p, const std::function<void(ProElement &)> &f)
{
    if (!slide_) return;
    ProSlide s = *slide_;
    auto l = s.elements();
    const auto i = scripturelook::index(p, s);
    if (i < 0) return;
    f(l[i]); s.setElements(l); change(s);
}
std::optional<ProElement> BibleLook::element(Part p) const { const auto i = slide_ ? scripturelook::index(p, *slide_) : -1; return i < 0 ? std::nullopt : std::optional(slide_->elements()[i]); }

QVariantMap BibleLook::style() const
{
    const auto e = element(Part(part_));
    if (!e) return {};
    const auto s = RichText::baseStyle(*e);
    const auto a = s.paragraph.alignment;
    const auto f = e->frame();
    return {{u"family"_s, fontbook::familyOf(s.character.font)}, {u"alignment"_s, a == ProElement::Alignment::Left ? 0 : a == ProElement::Alignment::Right ? 2 : 1}, {u"bold"_s, fontbook::isBold(s.character.font)}, {u"italic"_s, fontbook::isItalic(s.character.font)},
            {u"color"_s, s.character.color.color()}, {u"lines"_s, s.paragraph.lineHeightMultiple > 0 ? s.paragraph.lineHeightMultiple : 1.0}, {u"capitals"_s, s.character.caps == ProElement::Capitalization::AllCaps},
            {u"shadow"_s, e->textShadowEnabled()}, {u"bar"_s, e->fillEnabled()}, {u"barColor"_s, e->fillColor().value_or(ProColor::black()).color()}, {u"vertical"_s, int(e->verticalAlignment())},
            {u"x"_s, f.x}, {u"y"_s, f.y}, {u"width"_s, f.width}, {u"height"_s, f.height}};
}
void BibleLook::set(const QString &name, const QVariant &value)
{
    const double n = value.toDouble();
    const bool on = value.toBool();
    const ProColor color(value.value<QColor>());
    edit(Part(part_), [&](ProElement &e) {
        auto style = [&](auto f) { scripturelook::change(e, f); };
        auto frame = e.frame();
        if (name == u"family") scripturelook::setFamily(e, value.toString());
        else if (name == u"alignment") style([&](TextStyle &s) { s.paragraph.alignment = n == 0 ? ProElement::Alignment::Left : n == 2 ? ProElement::Alignment::Right : ProElement::Alignment::Center; });
        else if (name == u"bold") scripturelook::setTraits(e, on, {});
        else if (name == u"italic") scripturelook::setTraits(e, {}, on);
        else if (name == u"color") style([&](TextStyle &s) { s.character.color = color; });
        else if (name == u"lines") style([&](TextStyle &s) { s.paragraph.lineHeightMultiple = n; });
        else if (name == u"capitals") style([&](TextStyle &s) { s.character.caps = on ? ProElement::Capitalization::AllCaps : ProElement::Capitalization::None; });
        else if (name == u"shadow") scripturelook::setShadow(e, on);
        else if (name == u"bar") { e.setFillEnabled(on); if (on && !e.fillColor()) e.setFillColor(ProColor(0, 0, 0, 0.6)); }
        else if (name == u"barColor") e.setFillColor(color);
        else if (name == u"vertical") e.setVerticalAlignment(ProElement::VerticalAlignment(value.toInt()));
        else if (name == u"x") { frame.x = n; e.setFrame(frame); }
        else if (name == u"y") { frame.y = n; e.setFrame(frame); }
        else if (name == u"width") { frame.width = qMax(20.0, n); e.setFrame(frame); }
        else if (name == u"height") { frame.height = qMax(20.0, n); e.setFrame(frame); }
    });
}
void BibleLook::setFit(const QVariantMap &c)
{
    auto limit = [&](const QString &k) { const QVariant v = c.value(k); return v.isNull() || !v.canConvert<double>() ? std::optional<double>() : std::optional(v.toDouble()); };
    edit(Part(part_), [&](ProElement &e) {
        TextFit::edit(e, [&](TextFit &f) {
            if (c.contains(u"fills"_s)) f.fills = c.value(u"fills"_s).toBool();
            if (c.contains(u"size"_s)) { f.size = c.value(u"size"_s).toDouble(); f.isEven = true; f.fills = false; }
            if (c.contains(u"smallest"_s)) f.setSmallest(limit(u"smallest"_s));
            if (c.contains(u"largest"_s)) f.setLargest(limit(u"largest"_s));
        });
    });
}
void BibleLook::drag(int p, const QVariantMap &from, qreal dx, qreal dy, bool resizes)
{
    const QSizeF full = canvas();
    const double x = from.value(u"x"_s).toDouble(), y = from.value(u"y"_s).toDouble(), w = from.value(u"width"_s).toDouble(), h = from.value(u"height"_s).toDouble();
    auto snap = [](double v, double length, double all) { for (const double k : {0.0, (all - length) / 2, all - length}) if (std::abs(k - v) < all * 0.01) return k; return v; };
    const ProRect f = resizes ? ProRect{x, y, std::round(qMax(20.0, w + dx)), std::round(qMax(20.0, h + dy))} : ProRect{std::round(snap(x + dx, w, full.width())), std::round(snap(y + dy, h, full.height())), w, h};
    edit(Part(p), [&](ProElement &e) { e.setFrame(f); });
}
void BibleLook::arrange(int place)
{
    if (!slide_) return;
    const auto f = scripturelook::frames(scripturelook::Place(place), slide_->size());
    const auto old = element(Part::Reference);
    edit(Part::Verse, [&](ProElement &e) { e.setFrame(f.verse); });
    edit(Part::Reference, [&](ProElement &e) {
        e.setFrame(f.reference);
        if (old && old->frame().height > 0 && f.reference.height < RichText::baseStyle(e).character.size * 1.2) scripturelook::setSize(e, std::round(f.reference.height * 0.7));
    });
}
void BibleLook::startOver() { change(standard()); }
bool BibleLook::canEdit() const { return bool(bible->model->context->editSlide); }
void BibleLook::openEditor()
{
    if (!slide_ || !canEdit()) return;
    bible->setEditsLook(false);
    const QPointer<BibleLook> alive(this);
    bible->model->context->editSlide(u"Bible look"_s, *slide_, [alive](const ProSlide &s) { if (alive) alive->change(scripturelook::repaired(s)); });
}
bool BibleLook::isLive() const { const auto &s = bible->model->context->live()->slide(); return s && s->fits; }

// MARK: The sample
const std::optional<BibleLook::Shown> &BibleLook::shown() const
{
    if (!kept) {
        const VerseSpot spot = trial_ == 0 ? bible->spot() : bible->extreme(trial_ == 2);
        const auto s = bible->sample(spot);
        kept.emplace(s ? std::optional(Shown{s->slide, bible->title(spot), s->parts}) : std::nullopt);
    }
    return *kept;
}
/// The boxes stand for the words, which are drawn as on the screen: with every text, and as big as they really get.
QVariantList BibleLook::boxes() const
{
    QVariantList l;
    for (const auto p : {Part::Verse, Part::Reference})
        if (const auto e = element(p); e && (p == Part::Verse || hasReference())) {
            const auto f = e->frame();
            l.append(QVariantMap{{u"part"_s, int(p)}, {u"title"_s, p == Part::Verse ? u"Verse"_s : u"Reference"_s}, {u"x"_s, f.x}, {u"y"_s, f.y}, {u"width"_s, f.width}, {u"height"_s, f.height}, {u"rotation"_s, e->rotation()}});
        }
    return l;
}
QSizeF BibleLook::canvas() const { const ProSize s = slide_ ? slide_->size() : size(); return {s.width, s.height}; }
QVariantMap BibleLook::fit() const
{
    const auto e = element(Part(part_));
    if (!e) return {};
    const TextFit f(*e);
    double shown_ = 0;
    bool fits = true;
    if (const auto &s = shown()) for (const auto &w : s->slide.elements()) if (isTextBox(w) && (w.name() == theming::reference) == (part_ == 1)) { shown_ = TextFit::shown(w); fits = !TextLayout::overflows(w); break; }
    auto limit = [](const std::optional<double> &v) { return v ? QVariant(*v) : QVariant::fromValue(nullptr); };
    return {{u"fills"_s, f.fills}, {u"size"_s, f.size}, {u"smallest"_s, limit(f.smallest)}, {u"largest"_s, limit(f.largest)}, {u"isEven"_s, f.isEven}, {u"shown"_s, shown_}, {u"fits"_s, fits}};
}

// MARK: Fonts
void BibleLook::sortFonts()
{
    QString letters;
    if (bible->first() && !bible->first()->bible.books.isEmpty()) for (const QChar c : bible->first()->bible.books.first().name) if (c.isLetter()) letters += c;
    work::run(this, {}, [letters] {
        std::pair<QStringList, QStringList> out;
        for (const auto &f : fontbook::families()) {
            bool fits = false;
            if (!letters.isEmpty()) {
                const auto faces = fontbook::faces(f);
                const auto raw = faces.isEmpty() ? QRawFont() : fontbook::raw(faces.first().name);
                fits = raw.isValid() && std::all_of(letters.begin(), letters.end(), [&](QChar c) { return raw.supportsCharacter(c); });
            }
            (fits ? out.first : out.second).append(f);
        }
        return out;
    }, [this](const std::pair<QStringList, QStringList> &l) { if (l.first == fitting && l.second == others) return; fitting = l.first; others = l.second; emit fontsChanged(); });
}

} // namespace amvon
