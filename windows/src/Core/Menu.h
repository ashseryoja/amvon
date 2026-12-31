#pragma once
#include <QColor>
#include <QString>
#include <QVariantList>
#include <functional>
#include <optional>

namespace amvon {

/// One row of a menu, with what it does. A menu is a tree of these; `ListMenu.qml` draws it, `OpenMenu` carries out what was chosen.
/// `MenuRow("Repeat", [=] { … }).with("repeat").on(repeats).when(canRepeat)`
struct MenuRow {
    enum Kind { Command, Line, Heading };
    /// Something that is asked before it is done: a question to agree to, or a name to type.
    struct Asks { QString title, detail, action, value; bool wantsName = false; std::function<void(const QString &)> then; };
    Kind kind = Command;
    QString title, symbol;
    QColor dot = Qt::transparent;
    std::function<void()> run;
    std::optional<Asks> asks;
    bool enabled = true, danger = false, checkable = false, checked = false;
    QList<MenuRow> items;             ///< a menu of its own

    MenuRow() = default;
    MenuRow(const QString &t, std::function<void()> f, bool isEnabled = true) : title(t), run(std::move(f)), enabled(isEnabled) {}
    static MenuRow line() { MenuRow r; r.kind = Line; return r; }
    static MenuRow heading(const QString &t) { MenuRow r; r.kind = Heading; r.title = t; return r; }
    static MenuRow menu(const QString &t, const QList<MenuRow> &l, const QString &symbol = {}) { MenuRow r; r.title = t; r.items = l; r.symbol = symbol; r.enabled = !l.isEmpty(); return r; }
    /// Words that explain why there is nothing to choose.
    static MenuRow note(const QString &t) { MenuRow r; r.title = t; r.enabled = false; return r; }
    /// One of several choices, ticked when it is the current one.
    static MenuRow tick(const QString &t, bool isOn, std::function<void()> f) { return MenuRow(t, std::move(f)).on(isOn); }
    static MenuRow question(const QString &t, const QString &q, const QString &detail, const QString &action, std::function<void()> then) { MenuRow r; r.title = t; r.danger = true; r.asks = Asks{q, detail, action, {}, false, [then](const QString &) { then(); }}; return r; }
    static MenuRow name(const QString &t, const QString &q, const QString &value, std::function<void(const QString &)> then, const QString &action = QStringLiteral("Save")) { MenuRow r; r.title = t; r.asks = Asks{q, {}, action, value, true, std::move(then)}; return r; }
    MenuRow with(const QString &s) const { auto r = *this; r.symbol = s; return r; }
    MenuRow with(const QColor &c) const { auto r = *this; r.dot = c; return r; }
    MenuRow on(bool v) const { auto r = *this; r.checkable = true; r.checked = v; return r; }
    MenuRow when(bool v) const { auto r = *this; r.enabled = v; return r; }
    MenuRow asDanger() const { auto r = *this; r.danger = true; return r; }
};
using MenuRows = QList<MenuRow>;

/// The menu that is open: gives its rows to `ListMenu.qml` as plain values and knows them again by their number.
class OpenMenu {
public:
    QVariantList open(const MenuRows &l) { rows.clear(); return publish(l); }
    const MenuRow *row(int id) const { return id >= 0 && id < rows.size() ? &rows[id] : nullptr; }
private:
    QVariantList publish(const MenuRows &l);
    MenuRows rows;
};

} // namespace amvon
