#include "NamedColors.h"

namespace amvon {

Store<NamedColor> *NamedColors::store() const { auto *ws = AppContext::instance()->workspace(); return kind == u"labels" ? &ws->slideLabels : &ws->groupColors; }
void NamedColors::setOf(const QString &k)
{
    if (k == kind) return;
    if (!kind.isEmpty()) disconnect(store(), nullptr, this, nullptr);
    kind = k;
    connect(store(), &StoreBase::changed, this, &NamedColors::follow);
    beginResetModel();
    shown = store()->items();
    endResetModel();
    emit ofChanged();
    emit countChanged();
}
QVariant NamedColors::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= shown.size()) return {};
    const auto &c = shown[i.row()];
    switch (role) {
    case NameRole: return c.name;
    case ColorRole: return c.color.color();
    case KeyRole: return c.key.value_or(QString());
    case ClashRole: for (int k = 0; c.key && k < shown.size(); ++k) if (k != i.row() && shown[k].key == c.key) return true; return false;
    default: return {};
    }
}
/// The rows were changed here first, step by step. Whatever else changed the list, for example a file read again, replaces it.
void NamedColors::follow()
{
    if (shown == store()->items()) return;
    beginResetModel();
    shown = store()->items();
    endResetModel();
    emit countChanged();
}
template<class F> void NamedColors::change(int row, F f)
{
    if (row < 0 || row >= shown.size()) return;
    f(shown[row]);
    emit dataChanged(index(0), index(count() - 1));
    store()->set(shown);
}
void NamedColors::add()
{
    NamedColor c;
    c.name = kind == u"labels" ? QStringLiteral("New label") : QStringLiteral("New group");
    c.color = ProColor{0.42, 0.45, 0.50};
    beginInsertRows({}, count(), count());
    shown.append(c);
    endInsertRows();
    emit countChanged();
    store()->set(shown);
}
void NamedColors::remove(int row)
{
    if (row < 0 || row >= shown.size()) return;
    beginRemoveRows({}, row, row);
    shown.removeAt(row);
    endRemoveRows();
    emit countChanged();
    if (count()) emit dataChanged(index(0), index(count() - 1), {ClashRole});
    store()->set(shown);
}
void NamedColors::move(int row, int by)
{
    const int to = row + by;
    if (row < 0 || row >= shown.size() || to < 0 || to >= shown.size() || qAbs(by) != 1) return;
    beginMoveRows({}, row, row, {}, by > 0 ? to + 1 : to);
    shown.move(row, to);
    endMoveRows();
    store()->set(shown);
}
void NamedColors::setName(int row, const QString &name) { change(row, [&](NamedColor &c) { c.name = name; }); }
void NamedColors::setColor(int row, const QColor &color) { change(row, [&](NamedColor &c) { c.color = ProColor(color); }); }
void NamedColors::setKey(int row, const QString &key) { change(row, [&](NamedColor &c) { c.key = key.isEmpty() ? std::nullopt : std::optional(key); }); }

} // namespace amvon
