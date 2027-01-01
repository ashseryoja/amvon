#include "LibrarySearch.h"
#include <QFileInfo>
#include <algorithm>

namespace amvon {

LibrarySearch::LibrarySearch(AppContext *c, QObject *parent) : QObject(parent), rows(new SideList(this)), context(c)
{
    for (auto *p : {&reader, &seeker, &lister}) p->setMaxThreadCount(1);
    reader.setThreadPriority(QThread::LowPriority);
}
LibrarySearch::~LibrarySearch()
{
    if (stop) stop->store(true);
    ++turn;
    for (auto *p : {&reader, &seeker, &lister}) { p->clear(); p->waitForDone(); }
}

// MARK: Reading
void LibrarySearch::reindex()
{
    if (stop) stop->store(true);
    stop = std::make_shared<std::atomic_bool>(false);
    if (!reading) { reading = true; emit indexingChanged(); }
    QStringList planned;
    for (const auto &l : context->workspace()->playlists.items()) for (const auto &i : l.items) if (i.content.kind == PlaylistItem::Content::Kind::Presentation) planned.append(i.content.path);
    reader.start([this, stop = stop, planned, all = context->workspace()->libraries(), ws = context->workspace()] {
        QStringList paths;
        for (const auto &l : all) { if (stop->load()) return; paths += ws->presentations(l); }
        QStringList both = paths;
        for (const auto &p : planned) both.append(Workspace::locate(p, all));
        both.removeDuplicates();
        const auto announced = index.announcements(both, stop);
        if (stop->load()) return;
        QMetaObject::invokeMethod(this, [this, announced, stop] {
            if (stop->load()) return;
            QSet<QString> set;
            for (const auto &p : announced) set.insert(p.toLower());
            emit announcementsRead(set);
        }, Qt::QueuedConnection);
        if (!index.update(paths, stop)) return;
        QMetaObject::invokeMethod(this, [this, stop] { if (stop->load()) return; reading = false; emit indexingChanged(); run(); }, Qt::QueuedConnection);
    });
}

// MARK: Searching
void LibrarySearch::setQuery(const QString &q) { if (q == asked) return; asked = q; emit queryChanged(); run(); }
void LibrarySearch::run()
{
    const quint64 n = ++turn;
    if (asked.trimmed().isEmpty()) { if (!results.isEmpty()) { results.clear(); build(); } return; }
    seeker.clear();
    seeker.start([this, n, q = asked, first = preferred] {
        auto hits = index.search(q);
        std::stable_sort(hits.begin(), hits.end(), [&](const SearchHit &a, const SearchHit &b) { return a.score / 100 != b.score / 100 ? a.score / 100 > b.score / 100 : first.contains(a.path) && !first.contains(b.path); });
        QMetaObject::invokeMethod(this, [this, n, hits] { if (n != turn) return; results = hits; build(); }, Qt::QueuedConnection);
    });
}
void LibrarySearch::build()
{
    QList<SideRow> r;
    for (const auto &h : std::as_const(results)) {
        SideRow s;
        s.key = h.path;
        s.kind = QStringLiteral("hit");
        s.name = h.name;
        s.symbol = h.slide ? QStringLiteral("Slide %1").arg(h.slide) : QString();
        s.detail = h.snippet;
        s.open = !open.isEmpty() && files::same(h.path, open);
        r.append(s);
    }
    rows->setRows(r);
}
void LibrarySearch::findForPick(const QString &words)
{
    static const auto row = [](const QString &path, const QString &name) { return QVariantMap{{QStringLiteral("path"), path}, {QStringLiteral("name"), name}}; };
    const auto answer = [this](const QVariantList &r) { QMetaObject::invokeMethod(this, [this, r] { emit picksFound(r); }, Qt::QueuedConnection); };
    if (words.trimmed().isEmpty()) lister.start([answer, all = context->workspace()->libraries(), ws = context->workspace()] {
        QVariantList r;
        for (const auto &l : all) for (const auto &p : ws->presentations(l)) r.append(row(p, QFileInfo(p).completeBaseName()));
        answer(r);
    });
    else seeker.start([this, answer, words] {
        QVariantList r;
        for (const auto &h : index.search(words)) r.append(row(h.path, h.name));
        answer(r);
    });
}

} // namespace amvon
