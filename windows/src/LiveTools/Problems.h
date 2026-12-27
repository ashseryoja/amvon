#pragma once
#include "Core/Models.h"
#include <QAbstractListModel>
#include <QSet>
#include <qqmlregistration.h>

namespace amvon {

namespace macros {
/// Songs carry both an identifier and a name. The identifier decides; after moving between computers only the name may match.
const MacroSpec *find(const QString &id, const QString &name, const QList<MacroSpec> &list);
/// Whether a macro leads back to itself, directly or through others.
bool loops(const QString &id, const QList<MacroSpec> &list);
}

/// Things that went wrong during a show and would otherwise pass unnoticed. Each is reported once.
class Problems : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString first READ first NOTIFY countChanged)
public:
    struct Problem {
        QString id, title, detail;
        /// Set for macros a song asks for and nobody has, so one can be made in place.
        std::optional<QString> macroID;
        QString macroName;
        static Problem missing(const QString &what, const QString &id);
        static Problem missingMacro(const QString &id, const QString &name);
    };
    enum Role { ID = Qt::UserRole + 1, Title, Detail, Macro, MacroName };
    using QAbstractListModel::QAbstractListModel;
    const QList<Problem> &items() const { return list; }
    int count() const { return int(list.size()); }
    QString first() const { return list.isEmpty() ? QString() : list.first().title; }
    void report(const Problem &p);
    /// Stays reported, so it does not come back during this show.
    Q_INVOKABLE void dismiss(const QString &id);
    Q_INVOKABLE void dismissAll();
    /// Forgets missing macros that have turned up since; should they vanish again, that is news again.
    void recheck(const QList<MacroSpec> &macros);

    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{ID, "problemID"}, {Title, "title"}, {Detail, "detail"}, {Macro, "macroID"}, {MacroName, "macroName"}}; }
signals:
    void countChanged();
private:
    QList<Problem> list;
    QSet<QString> reported;
};

} // namespace amvon
