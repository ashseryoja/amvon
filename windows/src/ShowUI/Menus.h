#pragma once
#include "Core/Menu.h"
#include "ClearList.h"
#include "ShowModel.h"
#include "LibraryModel.h"

namespace amvon {

/// All menus of this module. In QML: `MenuTree { id: menu }`, `menu.show("slide", key)`.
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
    ShowModel *show;
    LibraryModel *lib;
    OpenMenu open;
};

} // namespace amvon
