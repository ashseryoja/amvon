#include "SlideModel.h"

namespace amvon {
SlideModel::SlideModel(QObject *parent) : QAbstractListModel(parent)
{
    connect(AppContext::instance()->documents(), &DocumentStore::currentChanged, this, &SlideModel::read);
    read();
}
void SlideModel::read() { beginResetModel(); auto *d = AppContext::instance()->documents()->current(); steps = d ? d->sequence() : QList<ProPresentation::Step>(); endResetModel(); }
QVariant SlideModel::data(const QModelIndex &i, int role) const
{
    const auto &s = steps[i.row()];
    switch (role) {
    case Qt::UserRole: return QVariant::fromValue(s.cue.slide().value_or(ProSlide()));
    case Qt::UserRole + 1: return s.cue.id();
    case Qt::UserRole + 2: return s.group.name();
    case Qt::UserRole + 3: return s.group.color().value_or(ProColor(0.3, 0.3, 0.3)).color();
    }
    return {};
}
void SlideModel::show(int row) { AppContext::instance()->commands()->show(steps[row].cue.id(), AppContext::instance()->documents()->current(), row); }
}
