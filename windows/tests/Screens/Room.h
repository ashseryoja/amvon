#pragma once
#include "../Render/Slides.h"
#include "Screens/Looks/LookController.h"
#include "Screens/Looks/MaskArt.h"
#include "Screens/Setup/ScreensModel.h"
#include <algorithm>

// A made-up hall for the tests of the setup pages: displays that are plugged in and out by hand, and everything the window "Screens" stands on.

namespace amvon::tests {

class PretendDisplays : public Displays {
public:
    QList<DisplayInfo> all;
    explicit PretendDisplays(const QList<DisplayInfo> &l) : all(l) {}
    QList<DisplayInfo> displays() const override { return all; }
    void plug(const QList<DisplayInfo> &l) { all = l; emit changed(); }
};
inline DisplayInfo builtIn() { return {1, QStringLiteral("A"), QStringLiteral("Built-in display"), QRectF(0, 0, 1512, 982), QSizeF(3024, 1964), 120, true}; }
inline DisplayInfo projector() { return {2, QStringLiteral("B"), QStringLiteral("Projector"), QRectF(1512, 0, 1920, 1080), QSizeF(1920, 1080), 60, false}; }

struct Room {
    Place place;
    Workspace &ws = place.ws;
    AppContext &context = place.context;
    PretendDisplays displays{{builtIn(), projector()}};
    Store<ScreensPreferences> preferences{ws.settingsPath(QStringLiteral("screens-preferences")), {ScreensPreferences()}};
    OutputController outputs{&context, &displays};
    LookController looks{&context, &preferences};
    setup::ScreensModel model{&context, &outputs, &looks, &preferences};

    const ScreenSpec &screen(int i) const { return ws.screens.items()[i]; }
    const LookSpec::Screen shownOn(const QUuid &id) const { return looks.current().screen(id); }
    /// Changes of Looks are told together, a moment later.
    void settle() const { QCoreApplication::processEvents(); }
    /// Chooses an entry of a menu by its words, "NDI signal/720p, 50" for one in a menu of its own.
    bool pick(const QString &menu, const QString &title, const QString &argument = {})
    {
        auto l = model.menus.entries(menu, argument);
        const auto way = title.split(u'/');
        for (qsizetype i = 0; i < way.size(); ++i) {
            const auto e = std::find_if(l.begin(), l.end(), [&](const auto &x) { return x.title == way[i]; });
            if (e == l.end() || !e->isEnabled) return false;
            if (i + 1 == way.size()) { if (e->action) e->action(); return true; }
            const auto below = e->items;
            l = below;
        }
        return false;
    }
    QStringList titles(const QString &menu, const QString &argument = {}) const { QStringList l; for (const auto &e : model.menus.entries(menu, argument)) if (e.kind == setup::MenuEntry::Kind::Item) l.append(e.title); return l; }
    QString ticked(const QString &menu, const QString &argument = {}) const { for (const auto &e : model.menus.entries(menu, argument)) if (e.isOn == true) return e.title; return {}; }
};
/// A column of a list: all names, all details.
inline QStringList column(const setup::Rows *r, const char *role) { QStringList l; for (int i = 0; i < r->count(); ++i) l.append(r->at(i).value(QLatin1String(role)).toString()); return l; }

} // namespace amvon::tests
