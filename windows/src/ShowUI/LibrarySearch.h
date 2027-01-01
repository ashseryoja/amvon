#pragma once
#include "Core/Feature.h"
#include "SearchIndex.h"
#include "SideList.h"
#include <QThreadPool>

namespace amvon {

/// Finds songs by their name and words in every library, while one is typing. Reading and searching happen in the background. In QML: `Show.library.search`.
class LibrarySearch : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(amvon::SideList *rows MEMBER rows CONSTANT)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool isIndexing READ isIndexing NOTIFY indexingChanged)
public:
    explicit LibrarySearch(AppContext *c, QObject *parent = nullptr);
    ~LibrarySearch() override;

    SideList *const rows;
    const QString &query() const { return asked; }
    void setQuery(const QString &q);
    const QList<SearchHit> &hits() const { return results; }
    /// These presentations come first within equal matches.
    void prefer(const QStringList &paths) { preferred = QSet<QString>(paths.begin(), paths.end()); }
    /// The presentation that is open is marked in the results.
    void setOpen(const QString &path) { open = path; build(); }

    /// Files came, went or changed: what is not known yet is read.
    void reindex();
    bool isIndexing() const { return reading; }
    /// True while files are read in the background: for tests.
    bool isBusy() const { return reading || reader.activeThreadCount() || seeker.activeThreadCount() || lister.activeThreadCount(); }

    /// For a list of its own: [{path, name}] for some words, or everything there is without words. The answer comes with `picksFound`.
    Q_INVOKABLE void findForPick(const QString &words);
signals:
    void queryChanged();
    void indexingChanged();
    void picksFound(const QVariantList &rows);
    /// Presentations of the libraries and the plans that go to the announcements layer, in small letters.
    void announcementsRead(const QSet<QString> &paths);
private:
    void run();
    void build();

    AppContext *context;
    SearchIndex index;
    SearchIndex::Stop stop;
    QString asked, open;
    QSet<QString> preferred;
    QList<SearchHit> results;
    bool reading = false;
    quint64 turn = 0;
    QThreadPool reader, seeker, lister;
};

} // namespace amvon
