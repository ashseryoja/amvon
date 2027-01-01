#include "PlanFiles.h"
#include <QFileInfo>

namespace amvon {

PlanFiles::PlanFiles(AppContext *c, QObject *parent) : QObject(parent), context(c) { pool.setMaxThreadCount(1); }
PlanFiles::~PlanFiles() { pool.clear(); pool.waitForDone(); }
QString PlanFiles::find(const PlaylistItem &i, const QList<Library> &all, const AppContext *c)
{
    if (i.content.path.isEmpty()) return {};
    if (i.content.kind == PlaylistItem::Content::Kind::Media) return c->resolve(QUrl::fromLocalFile(i.content.path)).value_or(QString());
    const QString p = Workspace::locate(i.content.path, all);
    return QFileInfo::exists(p) ? p : QString();
}
void PlanFiles::look(const QList<PlaylistItem> &items)
{
    pool.start([this, items, all = context->workspace()->libraries(), c = context] {
        QHash<QString, QString> found;
        for (const auto &i : items) if (!i.content.path.isEmpty()) found.insert(i.content.path, find(i, all, c));
        QMetaObject::invokeMethod(this, [this, found] { if (found == homes) return; homes = found; emit changed(); }, Qt::QueuedConnection);
    });
}

} // namespace amvon
