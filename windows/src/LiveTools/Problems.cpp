#include "Problems.h"
#include <QDebug>

namespace amvon {

static QString plain(const QString &s) { return s.trimmed().normalized(QString::NormalizationForm_KC).toCaseFolded(); }
const MacroSpec *macros::find(const QString &id, const QString &name, const QList<MacroSpec> &list)
{
    if (!id.isEmpty()) for (const auto &m : list) if (sameID(m.id, id)) return &m;
    if (name.isEmpty()) return nullptr;
    for (const auto &m : list) if (m.name == name) return &m;
    const QString wanted = plain(name);
    if (!wanted.isEmpty()) for (const auto &m : list) if (plain(m.name) == wanted) return &m;
    return nullptr;
}
bool macros::loops(const QString &id, const QList<MacroSpec> &list)
{
    QSet<QString> seen;
    QStringList queue{id};
    while (!queue.isEmpty()) {
        const auto *m = find(queue.takeLast(), {}, list);
        if (!m) continue;
        for (const auto &c : m->commands) {
            const auto *t = c.kind == Command::Kind::Macro ? find(c.text, c.name, list) : nullptr;
            if (!t) continue;
            if (sameID(t->id, id)) return true;
            if (!seen.contains(t->id)) { seen.insert(t->id); queue.append(t->id); }
        }
    }
    return false;
}

Problems::Problem Problems::Problem::missing(const QString &what, const QString &id) { return {what + u'/' + id, QStringLiteral("A %1 is missing").arg(what), QStringLiteral("Something asked for a %1 that was deleted.").arg(what), {}, {}}; }
Problems::Problem Problems::Problem::missingMacro(const QString &id, const QString &name)
{
    return {QStringLiteral("macro/") + id.toUpper() + u'/' + name, name.isEmpty() ? QStringLiteral("A macro is missing") : QStringLiteral("Macro “%1” is missing").arg(name),
            QStringLiteral("A slide or a control asked for it and nothing happened. Create it, or import it with your other macros."), id, name};
}
void Problems::report(const Problem &p)
{
    if (reported.contains(p.id)) return;
    reported.insert(p.id);
    beginInsertRows({}, count(), count());
    list.append(p);
    endInsertRows();
    emit countChanged();
    qWarning().noquote() << QStringLiteral("Amvon: %1. %2").arg(p.title, p.detail); // never through the code page of Windows
}
void Problems::dismiss(const QString &id)
{
    for (int i = 0; i < count(); ++i) if (list[i].id == id) {
        beginRemoveRows({}, i, i);
        list.removeAt(i);
        endRemoveRows();
        emit countChanged();
        return;
    }
}
void Problems::dismissAll()
{
    if (list.isEmpty()) return;
    beginRemoveRows({}, 0, count() - 1);
    list.clear();
    endRemoveRows();
    emit countChanged();
}
void Problems::recheck(const QList<MacroSpec> &all)
{
    const auto now = list;
    for (const auto &p : now) if (p.macroID && macros::find(*p.macroID, p.macroName, all)) { dismiss(p.id); reported.remove(p.id); }
}
QVariant Problems::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= count()) return {};
    const auto &p = list[i.row()];
    switch (role) {
    case ID: return p.id;
    case Title: return p.title;
    case Detail: return p.detail;
    case Macro: return p.macroID ? QVariant(*p.macroID) : QVariant();
    case MacroName: return p.macroName;
    default: return {};
    }
}

} // namespace amvon
