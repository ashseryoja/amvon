#include "Fields.h"
#include "Core/Words.h"
#include "Core/SlideActions.h"
#include "RichText.h"
#include <QSettings>
#include <cmath>

namespace amvon {

// MARK: Transitions and fonts to choose from
QVariantMap transitions::map(const Transition &t) { return {{QStringLiteral("kind"), int(t.kind)}, {QStringLiteral("duration"), t.duration}}; }
Transition transitions::read(const QVariantMap &m, Transition now)
{
    using Kind = Transition::Kind;
    if (const auto k = m.constFind(QStringLiteral("kind")); k != m.constEnd()) now.kind = Kind(qBound(0, k->toInt(), int(Kind::Wipe)));
    if (const auto d = m.constFind(QStringLiteral("duration")); d != m.constEnd()) now.duration = d->toDouble();
    now.duration = now.kind == Kind::Cut ? 0 : now.duration > 0 ? qBound(Transitions::least, now.duration, Transitions::most) : 0.5;
    return now;
}
QVariantList Transitions::kinds()
{
    QVariantList l;
    for (int k = 0; k <= int(Transition::Kind::Wipe); ++k) l.append(QVariantMap{{QStringLiteral("value"), k}, {QStringLiteral("title"), amvon::title(Transition::Kind(k))}});
    return l;
}
static const QString recentKey = QStringLiteral("editor/recentFonts");
QStringList FontList::recent()
{
    const auto all = fontbook::families();
    auto l = QSettings().value(recentKey).toStringList();
    l.removeIf([&](const QString &f) { return !all.contains(f); });
    return l;
}
void FontList::remember(const QString &family)
{
    if (family.isEmpty()) return;
    auto l = recent();
    l.removeAll(family); l.prepend(family);
    QSettings().setValue(recentKey, l.mid(0, 5));
}
QVariantList FontList::find(const QString &words, const QStringList &fitting)
{
    const SearchText wanted(words);
    QVariantList out;
    const auto add = [&](const QString &f, const QString &section) { if (wanted.matches(f)) out.append(QVariantMap{{QStringLiteral("title"), f}, {QStringLiteral("font"), f}, {QStringLiteral("section"), section}}); };
    const auto last = wanted.isEmpty() ? recent() : QStringList();
    for (const auto &f : last) add(f, QStringLiteral("Recent"));
    if (!fitting.isEmpty()) for (const auto &f : fitting) add(f, QStringLiteral("With the letters of this text"));
    for (const auto &f : fontbook::families()) if (!fitting.contains(f)) add(f, !fitting.isEmpty() ? QStringLiteral("Without these letters") : last.isEmpty() ? QString() : QStringLiteral("All"));
    return out;
}

// MARK: Sizes of text
static QVariant limit(const std::optional<double> &v) { return v ? QVariant(*v) : QVariant::fromValue(nullptr); }
QVariantMap textfit::map(const TextFit &f)
{
    return {{QStringLiteral("fills"), f.fills}, {QStringLiteral("size"), f.size}, {QStringLiteral("isEven"), f.isEven}, {QStringLiteral("smallest"), limit(f.smallest)}, {QStringLiteral("largest"), limit(f.largest)}};
}
QVariantMap textfit::map(const ProElement &e)
{
    auto m = map(TextFit(e));
    m[QStringLiteral("shown")] = TextFit::shown(e);
    m[QStringLiteral("fits")] = !TextLayout::overflows(e);
    return m;
}
void textfit::take(TextFit &f, const QVariantMap &change)
{
    const auto number = [](const QVariant &v) -> std::optional<double> {
        bool isNumber = false;
        const double d = v.toDouble(&isNumber);
        return isNumber && !v.isNull() && std::isfinite(d) ? std::optional(qBound(1.0, d, 2000.0)) : std::nullopt;
    };
    if (const auto i = change.constFind(QStringLiteral("fills")); i != change.constEnd()) f.fills = i->toBool();
    if (const auto i = change.constFind(QStringLiteral("smallest")); i != change.constEnd()) f.setSmallest(number(*i));
    if (const auto i = change.constFind(QStringLiteral("largest")); i != change.constEnd()) f.setLargest(number(*i));
    if (const auto i = change.constFind(QStringLiteral("size")); i != change.constEnd()) if (const auto v = number(*i)) { f.size = *v; f.isEven = true; f.fills = false; }
}

// MARK: Media
static const std::pair<MediaScaling, const char *> scalings[] = {{MediaScaling::Fill, "size:fill"}, {MediaScaling::Fit, "size:fit"}, {MediaScaling::Stretch, "size:stretch"}, {MediaScaling::FitWithBlur, "size:fitWithBlur"}};
static const std::pair<MediaEnd, const char *> ends[] = {{MediaEnd::Loop, "end:loop"}, {MediaEnd::Hold, "end:hold"}, {MediaEnd::Clear, "end:clear"}, {MediaEnd::Next, "end:next"}};
void MediaChoices::setItem(const QVariant &v)
{
    const auto next = v.canConvert<MediaItem>() ? std::optional(v.value<MediaItem>()) : std::nullopt;
    if (next == current) return;
    current = next;
    emit changed();
}
QVariantList MediaChoices::rows(const MediaItem &i, bool inList)
{
    QVariantList l;
    const auto row = [&](const QString &title, bool isHeader, bool checked = false, const char *choice = "") { l.append(QVariantMap{{QStringLiteral("title"), title}, {QStringLiteral("isHeader"), isHeader}, {QStringLiteral("checked"), checked}, {QStringLiteral("choice"), QString::fromLatin1(choice)}}); };
    if (i.kind != MediaItem::Kind::Audio) {
        row(QStringLiteral("Size on screen"), true);
        for (const auto &[s, choice] : scalings) row(title(s), false, i.scaling == s, choice);
    }
    const auto all = mediaEndChoices(i.kind, inList);
    if (all.isEmpty()) return l;
    const auto times = i.kind != MediaItem::Kind::Image && i.playback == PlaybackMode::Loop ? i.settings().loopCount : std::nullopt;
    row(i.kind == MediaItem::Kind::Image ? QStringLiteral("Time on screen") : QStringLiteral("Playback"), true);
    for (const auto &[e, choice] : ends) if (all.contains(e)) row(title(e, i), false, !times && mediaEnd(i) == e, choice);
    if (times) row(QStringLiteral("Loop %1 times").arg(*times), false, true);
    return l;
}
void MediaChoices::apply(const QString &choice, MediaItem &i, bool inList)
{
    for (const auto &[s, name] : scalings) if (choice == QLatin1String(name)) i.scaling = s;
    for (const auto &[e, name] : ends) if (choice == QLatin1String(name) && mediaEndChoices(i.kind, inList).contains(e)) amvon::apply(e, i);
}

} // namespace amvon
