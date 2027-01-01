#pragma once
#include <QAbstractListModel>
#include <QHash>
#include <QSet>

namespace amvon {

/// Rows with an identity of their own. A new list is taken over by single inserts, moves and removals, so the page keeps its place and only what changed is drawn again.
template<class T> class RowModel : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(rows.size()); }
    const QList<T> &list() const { return rows; }
    /// Null when there is no such row.
    const T *at(int row) const { return row >= 0 && row < rows.size() ? &rows[row] : nullptr; }

protected:
    QList<T> rows;
    void touch(int row, const QList<int> &roles) { if (row >= 0 && row < rows.size()) emit dataChanged(index(row), index(row), roles); }
    /// `id(row)`: a text that is different for every row. `diff(before, now)`: the roles that changed, none when nothing did.
    template<class ID, class Diff> void take(const QList<T> &next, ID id, Diff diff)
    {
        QHash<QString, int> target;
        target.reserve(next.size());
        for (int i = 0; i < next.size(); ++i) target.insert(id(next[i]), i);
        for (int last = int(rows.size()) - 1; last >= 0;) {
            if (target.contains(id(rows[last]))) { --last; continue; }
            int first = last;
            while (first > 0 && !target.contains(id(rows[first - 1]))) --first;
            beginRemoveRows({}, first, last);
            rows.remove(first, last - first + 1);
            endRemoveRows();
            last = first - 1;
        }
        QSet<QString> have;
        have.reserve(rows.size());
        for (const T &r : std::as_const(rows)) have.insert(id(r));
        for (int i = 0; i < next.size(); ++i) {
            const QString wanted = id(next[i]);
            if (i < rows.size() && id(rows[i]) == wanted) continue;
            if (!have.contains(wanted)) {
                int end = i + 1;
                while (end < next.size() && !have.contains(id(next[end]))) ++end;
                beginInsertRows({}, i, end - 1);
                rows.insert(i, end - i, T());
                for (int k = i; k < end; ++k) rows[k] = next[k];
                endInsertRows();
                i = end - 1;
                continue;
            }
            // One row that went further down is one move, not a move of everything it passed.
            if (i + 1 < rows.size() && id(rows[i + 1]) == wanted) {
                const int to = qMin(target.value(id(rows[i])), int(rows.size()) - 1);
                if (to > i) { beginMoveRows({}, i, i, {}, to + 1); rows.move(i, to); endMoveRows(); continue; }
            }
            int from = i + 1;
            while (id(rows[from]) != wanted) ++from;
            beginMoveRows({}, from, from, {}, i);
            rows.move(from, i);
            endMoveRows();
        }
        for (int i = 0; i < next.size(); ++i) {
            const QList<int> roles = diff(rows[i], next[i]);
            rows[i] = next[i];
            if (!roles.isEmpty()) touch(i, roles);
        }
    }
};

} // namespace amvon
