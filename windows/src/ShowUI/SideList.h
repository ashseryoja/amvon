#pragma once
#include "Options.h"
#include "Rows.h"
#include <QColor>
#include <qqmlregistration.h>

namespace amvon {

/// A row of the sidebar, whatever it stands for.
struct SideRow {
    /// Different for every row: a path, an identifier.
    QString key;
    /// head, library, playlist, folder, hint · presentation, media, header, placeholder · hit
    QString kind, name, symbol, detail;
    QColor color = Qt::transparent;
    bool picked = false, open = false, live = false, announced = false, announces = false, missing = false, inset = false;
    bool operator==(const SideRow &) const = default;
    /// The library or playlist a row of the sources stands for.
    ListSource source() const { return kind == u"library" ? ListSource::library(key.mid(8)) : kind == u"playlist" ? ListSource::playlist(QUuid::fromString(key.mid(9))) : ListSource(); }
};
class SideList : public RowModel<SideRow> {
    Q_OBJECT
    QML_ANONYMOUS
public:
    enum Role { KeyRole = Qt::UserRole, KindRole, NameRole, SymbolRole, DetailRole, ColorRole, PickedRole, OpenRole, LiveRole, AnnouncedRole, AnnouncesRole, MissingRole, InsetRole };
    using RowModel::RowModel;
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setRows(const QList<SideRow> &next);
    int rowOf(const QString &key) const { for (int i = 0; i < rows.size(); ++i) if (rows[i].key == key) return i; return -1; }
};

} // namespace amvon
