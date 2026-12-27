#pragma once
#include <QAbstractListModel>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

/// Rows of plain values for a page. Every row has a `key` of its own; a new list is taken over by single inserts, moves and removals, so the page keeps its place and only what changed is drawn again.
class RowList : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    struct Row { QString key; QVariantList values; };
    /// The names the page uses for the values, in their order. `key` comes by itself.
    explicit RowList(const QByteArrayList &roles, QObject *parent = nullptr) : QAbstractListModel(parent), names(roles) {}
    int count() const { return int(list.size()); }
    const QList<Row> &rows() const { return list; }
    void setRows(const QList<Row> &next);
    Q_INVOKABLE int indexOf(const QString &key) const { for (int i = 0; i < count(); ++i) if (list[i].key == key) return i; return -1; }
    Q_INVOKABLE QString keyAt(int row) const { return row >= 0 && row < count() ? list[row].key : QString(); }
    Q_INVOKABLE QVariant value(const QString &key, const QString &role) const;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
signals:
    void countChanged();
private:
    QByteArrayList names;
    QList<Row> list;
};

} // namespace amvon
