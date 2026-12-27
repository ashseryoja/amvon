#pragma once
#include "Core/Feature.h"

namespace amvon {

/// Names, colours and keys offered for groups; the same without keys for slide labels. `NamedColors { of: "groups" }`
class NamedColors : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    /// "groups" or "labels"
    Q_PROPERTY(QString of READ of WRITE setOf NOTIFY ofChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { NameRole = Qt::UserRole, ColorRole, KeyRole, ClashRole };
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{NameRole, "name"}, {ColorRole, "color"}, {KeyRole, "letter"}, {ClashRole, "clash"}}; }
    int count() const { return int(shown.size()); }
    const QString &of() const { return kind; }
    void setOf(const QString &k);
    Q_INVOKABLE void add();
    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE void move(int row, int by);
    Q_INVOKABLE void setName(int row, const QString &name);
    Q_INVOKABLE void setColor(int row, const QColor &c);
    /// Empty: no key.
    Q_INVOKABLE void setKey(int row, const QString &key);
signals:
    void ofChanged();
    void countChanged();
private:
    Store<NamedColor> *store() const;
    template<class F> void change(int row, F f);
    void follow();
    QString kind;
    QList<NamedColor> shown;
};

} // namespace amvon
