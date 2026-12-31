#pragma once
#include <QAbstractListModel>
#include <qqmlregistration.h>

namespace amvon::setup {

/// A short list for QML whose entries are plain objects: role `row`. `set` works out what is different, so a delegate stays the same one while its entry changes, and a drag goes on.
class Rows : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    /// The same as a plain list.
    Q_PROPERTY(QVariantList values READ values NOTIFY valuesChanged)
public:
    /// `key` tells entries apart.
    struct Row { QString key; QVariantMap value; bool operator==(const Row &) const = default; };
    using QAbstractListModel::QAbstractListModel;
    void set(const QList<Row> &rows);
    int count() const { return int(list.size()); }
    const QList<Row> &rows() const { return list; }
    QVariantList values() const { QVariantList l; for (const auto &r : list) l.append(r.value); return l; }
    Q_INVOKABLE QVariantMap at(int i) const { return i >= 0 && i < list.size() ? list[i].value : QVariantMap(); }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "row"}}; }
signals:
    void countChanged();
    void valuesChanged();
private:
    QList<Row> list;
};

} // namespace amvon::setup
