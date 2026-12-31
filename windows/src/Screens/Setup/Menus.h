#pragma once
#include "Core/Menu.h"
#include <QHash>

namespace amvon::setup {

/// Menus made anew each time they open. The setup window has one open at a time.
class Menus {
public:
    using Maker = std::function<MenuRows(const QString &argument)>;
    void add(const QString &name, Maker m) { makers.insert(name, std::move(m)); }
    /// What `ListMenu.qml` draws.
    QVariantList open(const QString &name, const QString &argument) { return now.open(entries(name, argument)); }
    void pick(int id) { if (const auto *r = now.row(id); r && r->run) { const auto f = r->run; f(); } }
    const MenuRows entries(const QString &name, const QString &argument) const { const auto m = makers.value(name); return m ? m(argument) : MenuRows(); }
private:
    QHash<QString, Maker> makers;
    OpenMenu now;
};

} // namespace amvon::setup
