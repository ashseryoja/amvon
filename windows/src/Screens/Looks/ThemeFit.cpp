#include "ThemeFit.h"
#include "Render/RichText.h"
#include "Render/SlideRenderer.h"
#include <QDateTime>
#include <QSet>
#include <algorithm>

namespace amvon::themefit {

static QString nameOf(const ProElement &e) { const auto n = e.name(); return n.isEmpty() ? QStringLiteral("Unnamed") : n; }

QList<Outside> outside(const ProSlide &theme)
{
    QList<Outside> r;
    const auto size = theme.size();
    for (const auto &e : theme.elements()) {
        const auto f = e.frame();
        const double all = f.width * f.height;
        if (e.isHidden() || all <= 0) continue;
        const double w = qMax(0.0, qMin(f.x + f.width, size.width) - qMax(f.x, 0.0)), h = qMax(0.0, qMin(f.y + f.height, size.height) - qMax(f.y, 0.0)), hidden = 1 - w * h / all;
        if (hidden > 0.02) r.append({nameOf(e), hidden});
    }
    return r;
}
QList<Overflow> overflows(const ProSlide &theme, const QList<ProPresentation::Step> &song)
{
    QSet<QString> unseen, seen;
    for (const auto &o : outside(theme)) if (o.hidden > 0.98) unseen.insert(o.name);
    QList<Overflow> r;
    int position = 0;
    for (const auto &s : song) {
        ++position;
        const auto id = s.cue.id();
        const auto slide = s.cue.slide();
        if (seen.contains(id) || !slide) continue;
        seen.insert(id);
        const auto styled = theming::apply(theme, *slide);
        for (const auto &e : styled.elements()) {
            if (!isTextBox(e) || unseen.contains(nameOf(e)) || !TextLayout::overflows(e)) continue;
            const TextLayout l(e);
            QString words = l.text.text;
            words.replace(u'\n', u' ').replace(QChar(0x2028), u' ');
            r.append({id, position, s.group.name(), e.name(), words, l.height / qMax(l.area.height(), 1.0)});
        }
    }
    return r;
}
static bool cuts(const ProElement &e) { return isTextBox(e) && (e.textScaling() == ProElement::Scaling::None || e.textScaling() == ProElement::Scaling::FontUp); }
QStringList boxesWithoutShrinking(const ProSlide &theme) { QStringList r; for (const auto &e : theme.elements()) if (cuts(e)) r.append(e.name()); return r; }

QString turnOnShrinking(const ThemeReference &ref, const Workspace &ws)
{
    const QString path = ws.themesPath() + u'/' + ref.theme + QStringLiteral("/Theme");
    const auto old = files::read(path);
    auto theme = old ? ProTheme::parse(*old) : std::nullopt;
    if (!theme) return QStringLiteral("The theme file cannot be read.");
    bool found = false;
    for (auto &s : theme->slides) {
        if (found || !sameID(s.id(), ref.slideID)) continue;
        found = true;
        auto slide = s.slide();
        auto l = slide.elements();
        for (auto &e : l) if (cuts(e)) e.setTextScaling(e.textScaling() == ProElement::Scaling::None ? ProElement::Scaling::FontDown : ProElement::Scaling::FontBoth);
        slide.setElements(l);
        s.setSlide(slide);
    }
    if (!found) return QStringLiteral("This theme slide no longer exists.");
    const auto now = theme->encoded();
    const auto again = ProTheme::parse(now);
    if (!again || again->encoded() != now || again->slides.size() != theme->slides.size() || !std::equal(again->slides.begin(), again->slides.end(), theme->slides.begin(), [](const auto &a, const auto &b) { return a.id() == b.id(); })) return QStringLiteral("The theme could not be checked after the change, so nothing was saved.");
    const QString stamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate).replace(u':', u'-');
    QString error;
    if (!files::write(files::freePath(ws.backupsPath(), files::safeName(QStringLiteral("Theme %1 %2").arg(QString(ref.theme).replace(u'/', u'-'), stamp)), QString()), *old, &error)) return error;
    if (!files::write(path, now, &error)) return error;
    return {};
}

} // namespace amvon::themefit
