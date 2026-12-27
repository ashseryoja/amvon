#pragma once
#include "Render/Items.h"
#include <QAbstractListModel>

namespace amvon {
/// Slides of the current presentation in running order.
class SlideModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit SlideModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex & = {}) const override { return int(steps.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "slide"}, {Qt::UserRole + 1, "cue"}, {Qt::UserRole + 2, "group"}, {Qt::UserRole + 3, "groupColor"}}; }
    Q_INVOKABLE void show(int row);
private:
    void read();
    QList<ProPresentation::Step> steps;
};
}
