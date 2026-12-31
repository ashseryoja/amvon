#include "Rows.h"

namespace amvon::setup {

void Rows::set(const QList<Row> &next)
{
    const auto before = values();
    QList<RowList::Row> l;
    for (const auto &r : next) l.append({r.key, {r.value}});
    setRows(l);
    if (values() != before) emit valuesChanged();
}

} // namespace amvon::setup
