#pragma once
#include "SlideEditor.h"
#include <QColor>
#include <QQmlPropertyMap>
#include <cmath>

namespace amvon::editor {

/// Values that a panel shows and changes, each under a name: in QML `sheet.now.opacity` and `sheet.set("opacity", 0.5)`.
/// A value that differs between the chosen objects is undefined.
class PropertySheet : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QQmlPropertyMap *now READ now CONSTANT)
public:
    explicit PropertySheet(QObject *parent = nullptr);
    QQmlPropertyMap *now() const { return values; }
    Q_INVOKABLE void set(const QString &key, const QVariant &value = {});
    /// Ctrl+Z and Ctrl+Y in a field in which nothing was typed since its value was taken: a step back or forward in the work itself. False for other keys.
    Q_INVOKABLE bool history(int key, int modifiers, int scan);
    /// Worked out at once.
    QVariant value(const QString &key) const;
protected:
    virtual void undo() {}
    virtual void redo() {}
    using Get = std::function<QVariant()>;
    using Set = std::function<void(const QVariant &)>;
    void add(const QString &page, const QString &key, Get get, Set set = {});
    /// Only the values of these pages are kept up to date.
    void setPages(const QStringList &p) { if (p != pages) { pages = p; refreshSoon(); } }
    void refreshSoon();
    void refresh();
private:
    struct Row { QString page; Get get; Set set; };
    QQmlPropertyMap *values;
    QHash<QString, Row> rows;
    QStringList pages;
    bool isWaiting = false;
};

/// The one value all have, or nothing.
template<class List, class F> auto common(const List &list, F get) -> std::optional<std::decay_t<decltype(get(list.first()))>>
{
    if (list.isEmpty()) return std::nullopt;
    const auto first = get(list.first());
    for (const auto &x : list) if (!(get(x) == first)) return std::nullopt;
    return first;
}
inline QVariant toVariant(const ProColor &c) { return QVariant::fromValue(c.color()); }
inline QVariant toVariant(const std::optional<ProColor> &c) { return c ? toVariant(*c) : QVariant(); }
template<class T> requires std::is_enum_v<T> QVariant toVariant(T v) { return int(v); }
template<class T> requires std::is_arithmetic_v<T> QVariant toVariant(T v) { return v; }
inline QVariant toVariant(const QString &v) { return v; }
template<class T> QVariant shown(const std::optional<T> &v) { return v ? toVariant(*v) : QVariant(); }

QVariantMap toMap(const ProShadow &s);
/// Changes what the map mentions.
void change(ProShadow &s, const QVariantMap &m);
QVariantMap toMap(const ProGradient &g);
void change(ProGradient &g, const QVariantMap &m);
inline ProColor colorFrom(const QVariant &v) { return ProColor(v.value<QColor>()); }
inline double degrees(double v) { return std::fmod(std::fmod(v, 360) + 360, 360); }

/// What styles of letters a panel is about, and how it changes them: those chosen on the canvas, or those of many slides.
struct StyleTarget {
    std::function<QList<TextStyle>()> styles;
    std::function<void(const QString &name, const Styling &change, bool paragraphs)> style;
    std::function<QList<ProElement>()> boxes;
    std::function<void(const QString &name, const std::function<void(ProElement &)> &change)> change;
    std::function<void(const std::function<void(TextFit &)> &change)> fit;
};
/// Fonts chosen lately, the last one first.
QStringList recentFonts();
void rememberFont(const QString &family);

} // namespace amvon::editor
