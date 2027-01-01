#pragma once
#include "Core/Feature.h"
#include <QThreadPool>

namespace amvon {

/// Where the files of a playlist are now, also when the workspace came from another computer.
class PlanFiles : public QObject {
    Q_OBJECT
public:
    explicit PlanFiles(AppContext *c, QObject *parent = nullptr);
    ~PlanFiles() override;
    /// Looks at once. Empty: it was not found.
    QString find(const PlaylistItem &i) const { return find(i, context->workspace()->libraries(), context); }
    /// Looks for the files of all these entries in the background: that may take a while when they lie on another computer.
    void look(const QList<PlaylistItem> &items);
    /// What came of it. Until a file was looked for it is thought to be where it was.
    QString home(const QString &path) const { const QString h = homes.value(path); return h.isEmpty() ? path : h; }
    bool isMissing(const QString &path) const { const auto h = homes.constFind(path); return h != homes.constEnd() && h->isEmpty(); }
    bool isBusy() const { return pool.activeThreadCount() > 0; }
signals:
    void changed();
private:
    /// On any thread.
    static QString find(const PlaylistItem &i, const QList<Library> &all, const AppContext *c);
    AppContext *context;
    QHash<QString, QString> homes; ///< by what is written in the plan; empty: nowhere
    QThreadPool pool;
};

} // namespace amvon
