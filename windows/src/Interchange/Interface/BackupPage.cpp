#include "BackupPage.h"
#include "Pages.h"
#include "Core/Desktop.h"
#include <QFileInfo>
#include <QLocale>

using namespace Qt::StringLiterals;

namespace amvon {

using Level = Report::Level;

BackupModel::BackupModel(PagesModel *p) : pages(p) { connect(&p->keeper, &BackupKeeper::changed, this, &BackupModel::show); }
void BackupModel::appear() { work::run(this, {}, [k = &pages->keeper] { k->refresh(); return 0; }, [this](int) { show(); }); }
std::optional<BackupFile> BackupModel::file(const QString &p) const
{
    if (other && other->path == p) return other;
    for (const auto &b : pages->keeper.files()) if (b.path == p) return b;
    return {};
}
void BackupModel::show()
{
    QList<RowList::Row> rows;
    const auto add = [&](const BackupFile &b, const QString &kind, bool foreign) {
        const auto d = b.created().toLocalTime();
        rows.append({b.path, {QLocale(QLocale::English).toString(d, u"d MMM yyyy 'at' "_s) + QLocale().toString(d.time(), QLocale::ShortFormat), kind, byteSize(b.bytes), foreign}});
    };
    const auto known = pages->keeper.files();
    if (other && !known.contains(*other)) add(*other, isFolder ? u"From a folder"_s : u"From a file"_s, true);
    for (const auto &b : known) add(b, title(b.manifest.kind), false);
    list.setRows(rows);
    if (list.indexOf(path) < 0) { path.clear(); select(list.keyAt(0)); }
    emit changed();
}
void BackupModel::select(const QString &p) { if (p == path && (result || p.isEmpty())) return; path = p; compare(); }
void BackupModel::compare()
{
    result.reset(); chosen.clear(); problem.clear();
    const int mine = ++round;
    emit changed();
    const auto b = file(path);
    if (!b) return;
    work::run(this, {}, [b = *b, root = pages->model.ws().root] { return backups::compare(b, root); }, [this, mine](const QList<backups::Part> &l) {
        if (mine != round) return;
        result = l;
        for (const auto &p : l) if (p.differs()) chosen.insert(p.id);
        emit changed();
    }, [this, mine](const QString &why) { if (mine != round) return; problem = why; emit changed(); });
}
QVariantList BackupModel::parts() const
{
    QVariantList l;
    if (result) for (const auto &p : *result) if (p.differs()) {
        QStringList words;
        if (p.id.startsWith(u"Settings/")) words.append(p.missing.isEmpty() ? u"differs"_s : u"missing now"_s);
        else { if (!p.missing.isEmpty()) words.append(counted(p.missing.size()) + u" missing now"_s); if (!p.changed.isEmpty()) words.append(counted(p.changed.size()) + u" changed"_s); }
        l.append(QVariantMap{{u"id"_s, p.id}, {u"title"_s, p.title}, {u"symbol"_s, p.symbol}, {u"detail"_s, words.join(u", "_s)}, {u"names"_s, (p.missing.mid(0, 15) + p.changed.mid(0, 15)).join(u'\n')}});
    }
    return l;
}
QString BackupModel::same() const
{
    QStringList l;
    if (result) for (const auto &p : *result) if (!p.differs()) l.append(p.title.toLower());
    return l.isEmpty() ? QString() : u"The same as now: "_s + l.join(u", "_s);
}
void BackupModel::toggle(const QString &id) { if (!chosen.remove(id)) chosen.insert(id); emit changed(); }
void BackupModel::makeNow()
{
    pages->job(u"backups"_s)->run(u"Saving everything"_s, [k = &pages->keeper](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
        Report r(u"Backup"_s);
        try {
            const auto b = k->make(BackupManifest::Kind::Manual, sign, p);
            r.add(Level::Done, QFileInfo(b.path).fileName(), plural(b.manifest.presentations, "presentation") + u", "_s + byteSize(b.bytes) + u'.');
            r.location = b.path;
        } catch (const Stopped &) { return {}; } catch (const Failure &e) { r.add(Level::Failed, u"The backup was not made"_s, e.text()); }
        return r;
    });
}
void BackupModel::take(const BackupFile &b, bool folder) { other = b; isFolder = folder; path = b.path; show(); compare(); }
void BackupModel::openFile()
{
    desktop::Choice c;
    c.title = u"Choose an Amvon backup"_s; c.kinds = u"Backups"_s; c.endings = {backups::extension};
    desktop::choose(c, [this](const QStringList &l) {
        work::run(this, {}, [p = l.value(0)] { return backups::open(p); }, [this](const BackupFile &b) { take(b, false); },
                  [this, p = l.value(0)](const QString &why) { Report r(u"Backup"_s); r.add(Level::Failed, QFileInfo(p).fileName(), why); pages->job(u"backups"_s)->setReport(r); });
    });
}
void BackupModel::openFolder()
{
    desktop::Choice c;
    c.title = u"Choose an Amvon folder copied from another computer: it holds Libraries and Settings"_s; c.folder = true;
    desktop::choose(c, [this](const QStringList &l) {
        packed = std::make_unique<QTemporaryDir>();
        pages->job(u"backups"_s)->run(u"Reading the folder"_s, [this, from = l.value(0), to = packed->path()](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
            try {
                const auto b = backups::fromWorkspace(from, to, sign, [&p](const Progress &x) { p({u"Reading the folder"_s, x.done, x.total}); });
                work::onMain([&] { take(b, true); });
                return {};
            } catch (const Stopped &) { return {}; }
            catch (const Failure &e) { Report r(u"Folder"_s); r.add(Level::Failed, QFileInfo(from).fileName(), e.text()); return r; }
        });
    });
}
void BackupModel::restore()
{
    const auto b = file(path);
    if (!b || chosen.isEmpty()) return;
    pages->job(u"backups"_s)->run(u"Restoring"_s, [b = *b, parts = chosen, k = &pages->keeper](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> { return k->restore(b, parts, sign, p); }, [this](const Report &) { compare(); });
}
void BackupModel::remove(const QString &p) { pages->keeper.remove(p); }
void BackupModel::reveal(const QString &p) { desktop::reveal({p.isEmpty() ? pages->keeper.folder() : p}); }

} // namespace amvon
