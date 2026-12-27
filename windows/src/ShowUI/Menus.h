#pragma once
#include "ShowModel.h"
#include "LibraryModel.h"

namespace amvon {

/// A menu as a tree of plain values. `MenuTree.qml` draws it; the row that is chosen comes back by its number.
struct MenuRow {
    enum Kind { Command, Line, Head };
    Kind kind = Command;
    QString title, symbol;
    QColor dot = Qt::transparent;
    std::function<void()> run;
    bool enabled = true, danger = false, checkable = false, checked = false;
    QList<MenuRow> items;

    MenuRow() = default;
    MenuRow(const QString &t, std::function<void()> f) : title(t), run(std::move(f)) {}
    static MenuRow line() { MenuRow r; r.kind = Line; return r; }
    static MenuRow head(const QString &t) { MenuRow r; r.kind = Head; r.title = t; return r; }
    static MenuRow menu(const QString &t, const QList<MenuRow> &l, const QString &symbol = {}) { MenuRow r; r.title = t; r.items = l; r.symbol = symbol; r.enabled = !l.isEmpty(); return r; }
    /// Words that explain why there is nothing to choose.
    static MenuRow note(const QString &t) { MenuRow r; r.title = t; r.enabled = false; return r; }
    MenuRow with(const QString &s) const { auto r = *this; r.symbol = s; return r; }
    MenuRow with(const QColor &c) const { auto r = *this; r.dot = c; return r; }
    MenuRow on(bool v) const { auto r = *this; r.checkable = true; r.checked = v; return r; }
    MenuRow when(bool v) const { auto r = *this; r.enabled = v; return r; }
    MenuRow asDanger() const { auto r = *this; r.danger = true; return r; }
};
using MenuRows = QList<MenuRow>;

/// Layers that can be taken off air, with their keys.
struct ClearTarget {
    OutputLayer layer;
    QString title, symbol;
    int key = 0; ///< F1 is everything; 0: none
    static const QList<ClearTarget> &all();
};

/// All menus of this module. In QML: `Menus.open(menu, "slide", key)`.
class Menus : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Menus)
    QML_SINGLETON
public:
    explicit Menus(ShowModel *m, QObject *parent = nullptr);
    ~Menus() override;
    static Menus *create(QQmlEngine *, QJSEngine *);
    /// The rows of a menu, by name: board, slide, transition, advance, view, layer, arrangement, arrangementActions, chip, screens, addLibrary, addPlaylist, addToPlaylist, source, row, hit, sizes
    Q_INVOKABLE QVariantList rows(const QString &name, const QVariant &what = {});
    /// The chosen row. Carried out when the menu has closed.
    Q_INVOKABLE void run(int id);

    MenuRows build(const QString &name, const QVariant &what = {});
    MenuRows slide(const QString &id);
    MenuRows board();
    MenuRows source(const SideRow &r);
    MenuRows entry(int row);
    MenuRows presentations(const QStringList &paths);
    MenuRows groupChoice(const std::function<void(const NamedColor &)> &f);
    MenuRows groupMenu(const SlideEntry::Group &g);
    static MenuRows transition(const std::optional<Transition> &current, const QString &inherited, const std::function<void(const std::optional<Transition> &)> &f);
    MenuRows action(const Cues &ids);
    static MenuRows media(const MediaItem &m, bool inList, const std::function<void(const std::function<void(MediaItem &)> &)> &change);
    MenuRows layer(const QStringList &paths);
    MenuRows addToPlaylist(const QUuid &list, const QUuid &before);
private:
    QVariantList publish(const MenuRows &l);
    ShowModel *show;
    LibraryModel *lib;
    QList<std::function<void()>> actions;
};

} // namespace amvon
