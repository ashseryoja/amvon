#include "Rows.h"

namespace amvon::setup {

QVariant Rows::data(const QModelIndex &i, int role) const { return role == Qt::UserRole && i.isValid() && i.row() < list.size() ? QVariant(list[i.row()].value) : QVariant(); }
void Rows::set(const QList<Row> &rows)
{
    if (rows == list) return;
    const auto before = list.size();
    const auto has = [](const QList<Row> &l, const QString &key) { for (const auto &r : l) if (r.key == key) return true; return false; };
    for (int i = int(list.size()) - 1; i >= 0; --i)
        if (!has(rows, list[i].key)) { beginRemoveRows({}, i, i); list.removeAt(i); endRemoveRows(); }
    for (int i = 0; i < rows.size(); ++i) {
        int from = i;
        while (from < list.size() && list[from].key != rows[i].key) ++from;
        if (from >= list.size()) { beginInsertRows({}, i, i); list.insert(i, rows[i]); endInsertRows(); continue; }
        if (from != i) { beginMoveRows({}, from, from, {}, i); list.move(from, i); endMoveRows(); }
        if (list[i].value != rows[i].value) { list[i].value = rows[i].value; emit dataChanged(index(i), index(i), {Qt::UserRole}); }
    }
    if (list.size() != before) emit countChanged();
    emit valuesChanged();
}

} // namespace amvon::setup
