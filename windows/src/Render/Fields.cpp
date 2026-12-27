#include "Fields.h"
#include "Core/SlideActions.h"
#include <cmath>

namespace amvon {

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

// MARK: Boxes
void SlideBoxes::setSlide(const QVariant &v)
{
    const auto s = v.value<ProSlide>();
    if (s == current) return;
    current = s;
    const auto before = list.size();
    list.clear();
    if (!s.raw.isEmpty()) for (const auto &e : s.elements()) {
        const auto f = e.frame();
        list.append(QVariantMap{{QStringLiteral("id"), e.id()}, {QStringLiteral("name"), e.name()}, {QStringLiteral("x"), f.x}, {QStringLiteral("y"), f.y}, {QStringLiteral("width"), f.width}, {QStringLiteral("height"), f.height}, {QStringLiteral("rotation"), e.rotation()}});
    }
    emit changed();
    if (before != list.size()) emit countChanged();
}
QRectF SlideBoxes::dragged(const QRectF &f, const QPointF &by, bool resizes, const QSizeF &s)
{
    const auto snap = [](double v, double length, double full) { for (const double p : {0.0, (full - length) / 2, full - length}) if (std::abs(p - v) < full * 0.01) return p; return v; };
    if (resizes) return {f.x(), f.y(), std::round(qMax(20.0, f.width() + by.x())), std::round(qMax(20.0, f.height() + by.y()))};
    return {std::round(snap(f.x() + by.x(), f.width(), s.width())), std::round(snap(f.y() + by.y(), f.height(), s.height())), f.width(), f.height()};
}
QVariant SlideBoxes::with(const QString &id, const QRectF &f) const
{
    auto s = current;
    auto all = s.elements();
    for (auto &e : all) if (sameID(e.id(), id)) e.setFrame({f.x(), f.y(), f.width(), f.height()});
    s.setElements(all);
    return QVariant::fromValue(s);
}
QVariant SlideBoxes::dragged(const QString &id, const QRectF &from, const QPointF &by, bool resizes) const { return with(id, dragged(from, by, resizes, size())); }
QVariant SlideBoxes::moved(const QString &id, const QPointF &by) const
{
    for (const auto &e : current.elements()) if (sameID(e.id(), id)) { const auto f = e.frame(); return with(id, {f.x + by.x(), f.y + by.y(), f.width, f.height}); }
    return slide();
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
