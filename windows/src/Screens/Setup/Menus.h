#pragma once
#include <QHash>
#include <QString>
#include <QVariantList>
#include <functional>

namespace amvon::setup {

/// One line of a menu, with what it does.
struct MenuEntry {
    enum class Kind { Item, Line, Heading };
    QString title;
    std::function<void()> action;
    /// With a value it is a choice: ticked when it is the current one.
    std::optional<bool> isOn;
    QList<MenuEntry> items;             ///< a menu of its own
    bool isEnabled = true, isDanger = false;
    Kind kind = Kind::Item;
    static MenuEntry line() { MenuEntry e; e.kind = Kind::Line; return e; }
    static MenuEntry heading(const QString &t) { MenuEntry e; e.title = t; e.kind = Kind::Heading; return e; }
    static MenuEntry item(const QString &t, std::function<void()> f, bool enabled = true) { MenuEntry e; e.title = t; e.action = std::move(f); e.isEnabled = enabled; return e; }
    static MenuEntry danger(const QString &t, std::function<void()> f, bool enabled = true) { auto e = item(t, std::move(f), enabled); e.isDanger = true; return e; }
    static MenuEntry tick(const QString &t, bool on, std::function<void()> f) { auto e = item(t, std::move(f)); e.isOn = on; return e; }
    static MenuEntry menu(const QString &t, const QList<MenuEntry> &l) { MenuEntry e; e.title = t; e.items = l; e.isEnabled = !l.isEmpty(); return e; }
};

/// Menus made anew each time they open. The setup window has one open at a time.
class Menus {
public:
    using Maker = std::function<QList<MenuEntry>(const QString &argument)>;
    void add(const QString &name, Maker m) { makers.insert(name, std::move(m)); }
    /// [{id, title, on, choice, enabled, danger, line, heading, items}]
    QVariantList open(const QString &name, const QString &argument);
    void pick(int id);
    const QList<MenuEntry> entries(const QString &name, const QString &argument) const { const auto m = makers.value(name); return m ? m(argument) : QList<MenuEntry>(); }
private:
    QVariantList describe(const QList<MenuEntry> &l);
    QHash<QString, Maker> makers;
    QHash<int, std::function<void()>> actions;
    int last = 0;
};

} // namespace amvon::setup
