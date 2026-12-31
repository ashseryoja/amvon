#include "SlideInfo.h"
#include "Render/ElementStyle.h"
#include <QFileInfo>
#include <QSet>

namespace amvon {

SlideInfo::SlideInfo(const ProCue &c, bool f) : cue(c), key(c.id().toUpper()), isEnabled(c.isEnabled()), fits(f)
{
    const auto list = cue.actions();
    for (const auto &a : list) if ((slide = a.slide())) break;
    hash = slide ? qHash(slide->raw.encoded()) : 0;
    if (const auto l = cue.label(); l && !l->text.isEmpty()) label = l;
    if (const auto k = cue.hotKey()) hotKey = ProKey::name(*k).value_or(QString());
    advance = cue.advance();
    if (slide && actions::setsTransition(slide->raw.message(5))) transition = amvon::transition(*slide);
    if (slide) for (const auto &e : slide->elements()) { if (linkedTimer(e)) hasTimer = true; if (e.fillEnabled()) if (const auto m = e.fillMedia()) media.append(*m); }
    int place = 0;
    for (const auto &a : list) {
        if (const auto m = a.media()) {
            media.insert(place++, *m);
            if (!backdrop && a.isEnabled() && (m->content() == ProMedia::Content::Image || m->content() == ProMedia::Content::Video)) backdrop = m;
        }
        if (a.is(ProAction::Slide) || a.is(ProAction::SlideDestination)) continue;
        const auto [symbol, title] = face(a);
        badges.append({a.id(), symbol, title, a.isEnabled(), a.typeCode()});
    }
    if (backdrop) hash = qHashMulti(hash, backdrop->raw.encoded());
}
std::pair<QString, QString> SlideInfo::face(const ProAction &a)
{
    const auto r = a.reference();
    const QString name = r ? r->name : a.name();
    auto t = [&](const char *kind) { return name.isEmpty() ? QString::fromLatin1(kind) : QString::fromLatin1(kind) + QStringLiteral(": ") + name; };
    auto s = [](const char *symbol) { return QString::fromLatin1(symbol); };
    switch (a.typeCode()) {
    case ProAction::Media: {
        const auto m = a.media();
        const auto u = m ? m->url() : std::nullopt;
        const QString file = u ? QFileInfo(u->path()).completeBaseName() : QString();
        switch (m ? m->content() : ProMedia::Content::Unknown) {
        case ProMedia::Content::Audio: return {s("speaker.wave.2"), QStringLiteral("Audio: ") + file};
        case ProMedia::Content::Video: return {s("film"), QStringLiteral("Video: ") + file};
        case ProMedia::Content::Image: return {s("photo"), QStringLiteral("Picture: ") + file};
        default: return {s("photo.on.rectangle"), QStringLiteral("Media: ") + file};
        }
    }
    case ProAction::Macro: return {s("square.stack.3d.up"), t("Macro")};
    case ProAction::Look: return {s("rectangle.3.group"), t("Look")};
    case ProAction::Timer: return {s("timer"), t("Timer")};
    case ProAction::Prop: return {s("seal"), t("Prop")};
    case ProAction::Message: return {s("text.bubble"), t("Message")};
    case ProAction::Mask: return {s("theatermasks"), t("Mask")};
    case ProAction::Clear: return {s("xmark.circle"), a.name().isEmpty() ? QStringLiteral("Clear") : a.name()};
    case ProAction::ClearGroup: return {s("xmark.circle"), t("Clear group")};
    case ProAction::Stage: { QStringList l; for (const auto &x : a.stageAssignments()) l.append(x.layoutName); return {s("person.wave.2"), QStringLiteral("Stage: ") + l.join(QStringLiteral(", "))}; }
    case ProAction::Communication: return {s("antenna.radiowaves.left.and.right"), t("Device command")};
    case ProAction::AudioInput: return {s("mic"), t("Audio input")};
    default: return {s("bolt"), name.isEmpty() ? QStringLiteral("Action %1").arg(a.typeCode()) : name};
    }
}

namespace slidework {

static ProSlide dressed(const SlideInfo &i, const ProSlide &s, const std::optional<ThemeLook> &t)
{
    if (i.fits && t && t->isScripture) return theming::scripture(t->slide, s);
    const auto theme = t ? std::optional(t->slide) : std::nullopt;
    return i.fits ? theming::fit(theme, s) : theming::apply(theme, s);
}
bool needsPicture(const SlideInfo &i, const std::optional<ThemeLook> &t, bool backdrop) { return i.slide && (t || i.fits || (backdrop && i.backdrop && !i.slide->drawsBackground())); }

QStringList missing(const SlideInfo &i, const Finder &find)
{
    QStringList names;
    for (const auto &m : i.media) if (!find(m)) { const auto u = m.url(); names.append(u ? QFileInfo(u->path()).fileName() : QStringLiteral("?")); }
    return names;
}
SlideFacts facts(const SlideInfo &i, const std::optional<ThemeLook> &theme, bool backdrop, const Finder &find)
{
    SlideFacts f;
    f.missing = missing(i, find);
    if (!i.slide) return f;
    ProSlide shown = theme || i.fits ? dressed(i, *i.slide, theme) : *i.slide;
    const auto canvas = shown.size();
    for (const auto &e : shown.elements()) {
        // A box that lies outside the picture is hidden on purpose; only visible text can be cut off.
        const auto r = e.frame();
        if (r.x < canvas.width && r.y < canvas.height && r.x + r.width > 0 && r.y + r.height > 0 && !e.isHidden() && TextLayout::overflows(e)) { f.overflows = true; break; }
    }
    QStringList words;
    // A text that counts along with a timer is stored empty: the name of the timer tells what it is.
    for (const auto &e : i.slide->elements()) {
        if (e.isHidden()) continue;
        QString s = RichText::plain(e).trimmed();
        if (s.isEmpty()) s = linkedTimer(e).value_or(s);
        if (!s.isEmpty()) words.append(s);
    }
    f.text = words.join(u'\n');
    if (!needsPicture(i, theme, backdrop)) return f;
    if (backdrop && i.backdrop && !shown.drawsBackground())
        if (const auto file = find(*i.backdrop)) {
            ProMedia m = *i.backdrop;
            m.setUrl(QUrl::fromLocalFile(*file));
            setScaling(m, PictureScaling::Fill);
            ProElement e(QString(), {0, 0, canvas.width, canvas.height});
            e.setFillEnabled(true);
            fillWith(e, m);
            auto all = shown.elements();
            all.prepend(e);
            shown.setElements(all);
        }
    f.picture = shown;
    return f;
}
} // namespace slidework

} // namespace amvon
