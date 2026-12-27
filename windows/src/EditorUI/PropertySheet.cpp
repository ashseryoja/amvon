#include "PropertySheet.h"
#include <QKeyEvent>
#include <QSettings>
#include <algorithm>

namespace amvon::editor {

PropertySheet::PropertySheet(QObject *parent) : QObject(parent), values(QQmlPropertyMap::create(this)) {}
void PropertySheet::add(const QString &page, const QString &key, Get get, Set set)
{
    rows.insert(key, {page, std::move(get), std::move(set)});
    // Known from the start, so that a page which is open already hears of it.
    values->insert(key, QVariant());
}
void PropertySheet::set(const QString &key, const QVariant &value) { if (const auto i = rows.constFind(key); i != rows.constEnd() && i->set) { const auto f = i->set; f(value); } }
bool PropertySheet::history(int key, int modifiers, int scan)
{
    static const KeyShortcut back("Ctrl+Z"), on("Ctrl+Y"), again("Ctrl+Shift+Z");
    const KeyShortcut k(QKeyEvent(QEvent::KeyPress, key, Qt::KeyboardModifiers(modifiers), quint32(scan), 0, 0));
    if (k.matches(back)) undo(); else if (k.matches(on) || k.matches(again)) redo(); else return false;
    return true;
}
QVariant PropertySheet::value(const QString &key) const { const auto i = rows.constFind(key); return i != rows.constEnd() && i->get ? i->get() : QVariant(); }
void PropertySheet::refreshSoon()
{
    if (isWaiting) return;
    isWaiting = true;
    QMetaObject::invokeMethod(this, [this] { refresh(); }, Qt::QueuedConnection);
}
void PropertySheet::refresh()
{
    isWaiting = false;
    for (auto i = rows.constBegin(); i != rows.constEnd(); ++i) if (i->get && (i->page.isEmpty() || pages.contains(i->page))) if (const QVariant v = i->get(); v != values->value(i.key())) values->insert(i.key(), v);
}

QVariantMap toMap(const ProShadow &s) { return {{QStringLiteral("color"), toVariant(s.color)}, {QStringLiteral("opacity"), s.opacity}, {QStringLiteral("offset"), s.offset}, {QStringLiteral("blur"), s.blur}, {QStringLiteral("angle"), s.angle}}; }
void change(ProShadow &s, const QVariantMap &m)
{
    const auto real = [&](const char *key, double &v) { if (const auto i = m.constFind(QLatin1String(key)); i != m.constEnd()) v = i->toDouble(); };
    real("opacity", s.opacity); real("offset", s.offset); real("blur", s.blur); real("angle", s.angle);
    if (const auto i = m.constFind(QStringLiteral("color")); i != m.constEnd()) s.color = colorFrom(*i);
}
QVariantMap toMap(const ProGradient &g)
{
    QVariantList stops;
    for (const auto &s : g.stops) stops.append(QVariantMap{{QStringLiteral("color"), toVariant(s.color)}, {QStringLiteral("position"), s.position}});
    return {{QStringLiteral("kind"), int(g.kind)}, {QStringLiteral("angle"), g.angle}, {QStringLiteral("stops"), stops}};
}
static ProColor mix(const ProColor &a, const ProColor &b, double t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }
void change(ProGradient &g, const QVariantMap &m)
{
    const auto has = [&](const char *key) { return m.contains(QLatin1String(key)); };
    const auto v = [&](const char *key) { return m.value(QLatin1String(key)); };
    const int i = v("stop").toInt();
    if (has("kind")) g.kind = ProGradient::Kind(v("kind").toInt());
    if (has("angle")) g.angle = v("angle").toDouble();
    if (has("add")) {
        // A new colour between its neighbours changes nothing until it is given another one.
        const double at = qBound(0.0, v("add").toDouble(), 1.0);
        auto sorted = g.stops;
        std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.position < b.position; });
        if (sorted.isEmpty()) return;
        auto a = sorted.first(), b = sorted.last();
        for (const auto &s : sorted) if (s.position <= at) a = s;
        for (auto s = sorted.crbegin(); s != sorted.crend(); ++s) if (s->position >= at) b = *s;
        g.stops.append({mix(a.color, b.color, b.position > a.position ? (at - a.position) / (b.position - a.position) : 0), std::round(at * 100) / 100});
    }
    if (has("reverse")) { std::reverse(g.stops.begin(), g.stops.end()); for (auto &s : g.stops) s.position = 1 - s.position; }
    if (i < 0 || i >= g.stops.size()) return;
    if (has("color")) g.stops[i].color = colorFrom(v("color"));
    if (has("position")) g.stops[i].position = qBound(0.0, v("position").toDouble(), 1.0);
    if (has("remove") && g.stops.size() > 2) g.stops.removeAt(i);
}

QStringList recentFonts()
{
    const auto all = fontbook::families();
    auto l = QSettings().value(QStringLiteral("editor/recentFonts")).toStringList();
    l.removeIf([&](const QString &f) { return !all.contains(f); });
    return l;
}
void rememberFont(const QString &family)
{
    auto l = recentFonts();
    l.removeAll(family); l.prepend(family);
    QSettings().setValue(QStringLiteral("editor/recentFonts"), l.mid(0, 5));
}

} // namespace amvon::editor
