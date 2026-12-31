#pragma once
#include "Core/RowList.h"

namespace amvon::setup {

/// A short list for QML whose entries are plain objects: role `row`. A delegate stays the same one while its entry changes, so a drag goes on.
class Rows : public RowList {
    Q_OBJECT
    QML_ANONYMOUS
    /// The same as a plain list.
    Q_PROPERTY(QVariantList values READ values NOTIFY valuesChanged)
public:
    /// `key` tells entries apart.
    struct Row { QString key; QVariantMap value; };
    explicit Rows(QObject *parent = nullptr) : RowList({"row"}, parent) {}
    void set(const QList<Row> &next);
    QVariantList values() const { QVariantList l; for (int i = 0; i < count(); ++i) l.append(at(i)); return l; }
    Q_INVOKABLE QVariantMap at(int i) const { return i >= 0 && i < count() ? rows()[i].values.first().toMap() : QVariantMap(); }
signals:
    void valuesChanged();
};

} // namespace amvon::setup
