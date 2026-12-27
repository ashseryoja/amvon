#pragma once
#include "Core/Feature.h"

namespace amvon {

/// Layers that can be taken off air, with their keys.
struct ClearTarget {
    OutputLayer layer;
    QString title, symbol;
    int key = 0; ///< F1 is everything; 0: none
    static const QList<ClearTarget> &all();
};

/// The layers and whether something is on them, for the clear buttons.
class ClearList : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    /// Something is on any of them.
    Q_PROPERTY(bool any READ any NOTIFY anyChanged)
public:
    enum Role { TitleRole = Qt::UserRole, SymbolRole, LetterRole, OnRole };
    explicit ClearList(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(ClearTarget::all().size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{TitleRole, "title"}, {SymbolRole, "symbol"}, {LetterRole, "letter"}, {OnRole, "on"}}; }
    bool any() const { return on.contains(true); }
    /// −1 clears everything.
    Q_INVOKABLE void clear(int row);
signals:
    void anyChanged();
private:
    void look();
    QList<bool> on;
};

} // namespace amvon
