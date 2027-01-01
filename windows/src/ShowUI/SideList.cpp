#include "SideList.h"

namespace amvon {

QHash<int, QByteArray> SideList::roleNames() const
{
    return {{KeyRole, "key"}, {KindRole, "kind"}, {NameRole, "name"}, {SymbolRole, "symbol"}, {DetailRole, "detail"}, {ColorRole, "color"}, {PickedRole, "picked"}, {OpenRole, "open"}, {LiveRole, "live"},
            {AnnouncedRole, "announced"}, {AnnouncesRole, "announces"}, {MissingRole, "missing"}, {InsetRole, "inset"}};
}
QVariant SideList::data(const QModelIndex &at, int role) const
{
    if (!at.isValid() || at.row() >= rows.size()) return {};
    const auto &r = rows[at.row()];
    switch (role) {
    case KeyRole: return r.key;
    case KindRole: return r.kind;
    case NameRole: return r.name;
    case SymbolRole: return r.symbol;
    case DetailRole: return r.detail;
    case ColorRole: return r.color;
    case PickedRole: return r.picked;
    case OpenRole: return r.open;
    case LiveRole: return r.live;
    case AnnouncedRole: return r.announced;
    case AnnouncesRole: return r.announces;
    case MissingRole: return r.missing;
    case InsetRole: return r.inset;
    default: return {};
    }
}
void SideList::setRows(const QList<SideRow> &next)
{
    take(next, [](const SideRow &r) { return r.key; }, [](const SideRow &a, const SideRow &b) {
        QList<int> r;
        if (a == b) return r;
        if (a.kind != b.kind) r << KindRole;
        if (a.name != b.name) r << NameRole;
        if (a.symbol != b.symbol) r << SymbolRole;
        if (a.detail != b.detail) r << DetailRole;
        if (a.color != b.color) r << ColorRole;
        if (a.picked != b.picked) r << PickedRole;
        if (a.open != b.open) r << OpenRole;
        if (a.live != b.live) r << LiveRole;
        if (a.announced != b.announced) r << AnnouncedRole;
        if (a.announces != b.announces) r << AnnouncesRole;
        if (a.missing != b.missing) r << MissingRole;
        if (a.inset != b.inset) r << InsetRole;
        return r;
    });
}

} // namespace amvon
