#include "Menus.h"

namespace amvon::setup {

QVariantList Menus::open(const QString &name, const QString &argument) { actions.clear(); return describe(entries(name, argument)); }
void Menus::pick(int id) { if (const auto f = actions.value(id)) f(); }
QVariantList Menus::describe(const QList<MenuEntry> &l)
{
    QVariantList r;
    for (const auto &e : l) {
        const int id = ++last;
        if (e.action) actions.insert(id, e.action);
        r.append(QVariantMap{{"id", id}, {"title", e.title}, {"on", e.isOn.value_or(false)}, {"choice", e.isOn.has_value()}, {"enabled", e.isEnabled}, {"danger", e.isDanger},
                             {"line", e.kind == MenuEntry::Kind::Line}, {"heading", e.kind == MenuEntry::Kind::Heading}, {"items", describe(e.items)}});
    }
    return r;
}

} // namespace amvon::setup
