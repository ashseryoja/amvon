#include "RowList.h"
#include <QHash>
#include <QSet>

namespace amvon {

void RowList::setRows(const QList<Row> &next)
{
    const auto before = list.size();
    QHash<QString, int> target;
    for (int i = 0; i < next.size(); ++i) target.insert(next[i].key, i);
    for (int last = count() - 1; last >= 0;) {
        if (target.contains(list[last].key)) { --last; continue; }
        int first = last;
        while (first > 0 && !target.contains(list[first - 1].key)) --first;
        beginRemoveRows({}, first, last);
        list.remove(first, last - first + 1);
        endRemoveRows();
        last = first - 1;
    }
    QSet<QString> have;
    for (const auto &r : std::as_const(list)) have.insert(r.key);
    for (int i = 0; i < next.size(); ++i) {
        const QString &wanted = next[i].key;
        if (i < count() && list[i].key == wanted) continue;
        if (!have.contains(wanted)) {
            beginInsertRows({}, i, i);
            list.insert(i, next[i]);
            have.insert(wanted);
            endInsertRows();
            continue;
        }
        // One row that went further down is one move, not a move of everything it passed.
        if (i + 1 < count() && list[i + 1].key == wanted) {
            const int to = qMin(target.value(list[i].key), count() - 1);
            if (to > i) { beginMoveRows({}, i, i, {}, to + 1); list.move(i, to); endMoveRows(); if (list[i].key == wanted) continue; }
        }
        const int from = indexOf(wanted);
        if (from <= i) continue; // the same key twice
        beginMoveRows({}, from, from, {}, i);
        list.move(from, i);
        endMoveRows();
    }
    for (int i = 0; i < qMin(int(next.size()), count()); ++i) {
        if (list[i].key != next[i].key) continue;
        QList<int> roles;
        for (int k = 0; k < next[i].values.size(); ++k) if (k >= list[i].values.size() || list[i].values[k] != next[i].values[k]) roles.append(Qt::UserRole + 2 + k);
        if (roles.isEmpty()) continue;
        list[i] = next[i];
        emit dataChanged(index(i), index(i), roles);
    }
    if (list.size() != before) emit countChanged();
}
QVariant RowList::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= count()) return {};
    if (role == Qt::UserRole + 1) return list[i.row()].key;
    return list[i.row()].values.value(role - Qt::UserRole - 2);
}
QVariant RowList::value(const QString &key, const QString &role) const
{
    const int i = indexOf(key);
    return i < 0 ? QVariant() : role == u"key" ? QVariant(key) : list[i].values.value(names.indexOf(role.toUtf8()));
}
QHash<int, QByteArray> RowList::roleNames() const
{
    QHash<int, QByteArray> h{{Qt::UserRole + 1, "key"}};
    for (int i = 0; i < names.size(); ++i) h.insert(Qt::UserRole + 2 + i, names[i]);
    return h;
}

} // namespace amvon
