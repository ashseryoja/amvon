#include "FilesPage.h"
#include "Pages.h"
#include "Core/Desktop.h"
#include "Interchange/Files/Documents.h"
#include <QFileInfo>

using namespace Qt::StringLiterals;

namespace amvon {

void FilesModel::appear() { if (const QString q = launch::option("--query"); !q.isEmpty() && count() == 0 && !pages->job(u"files"_s)->hasReport()) add({q}, [this] { if (launch::runs()) start(); }); }
void FilesModel::choose()
{
    desktop::Choice c;
    c.title = u"Choose texts, slides, PDFs, pictures, presentations or bundles"_s;
    c.kinds = u"Files Amvon can import"_s;
    c.endings = QStringList(textimport::extensions()) + QStringList{u"pptx"_s, u"ppsx"_s, u"pdf"_s, u"pro"_s, u"zip"_s, u"usfm"_s, u"sfm"_s, u"osis"_s, u"xml"_s, u"spb"_s, u"db3"_s} + bundles::extensions + pictureimport::extensions();
    c.many = true;
    desktop::choose(c, [this](const QStringList &l) { add(l); });
}
void FilesModel::chooseFolder()
{
    desktop::Choice c;
    c.title = u"Choose a folder with files to import"_s;
    c.folder = true;
    desktop::choose(c, [this](const QStringList &l) { add(l); });
}
void FilesModel::drop(const QList<QUrl> &urls) { QStringList l; for (const auto &u : urls) if (u.isLocalFile()) l.append(u.toLocalFile()); add(l); }
void FilesModel::add(const QStringList &paths, std::function<void()> then)
{
    if (paths.isEmpty()) return;
    pages->job(u"files"_s)->close();
    struct Found { QList<RowList::Row> rows; QList<int> kinds; };
    // Folders may be large, and an archive has to be opened to know what it is.
    work::run(this, {}, [paths] {
        Found f;
        for (const auto &p : fileimport::expand(paths)) {
            const auto k = fileimport::kind(p);
            using K = fileimport::Kind;
            f.rows.append({medialink::key(p), {QFileInfo(p).fileName(), p, fileimport::title(k), fileimport::symbol(k), k == K::Other || k == K::Media || k == K::Backup}});
            f.kinds.append(int(k));
        }
        return f;
    }, [this, then](const Found &f) {
        auto rows = list.rows();
        for (qsizetype i = 0; i < f.rows.size(); ++i) if (!kindOf.contains(f.rows[i].key)) { rows.append(f.rows[i]); kindOf.insert(f.rows[i].key, f.kinds[i]); }
        take(rows);
        if (then) then();
    });
}
void FilesModel::take(const QList<RowList::Row> &rows)
{
    list.setRows(rows);
    QHash<QString, int> left;
    kinds.clear();
    for (const auto &r : rows) { const int k = kindOf.value(r.key); left.insert(r.key, k); kinds.insert(k); }
    kindOf = left;
    emit changed();
}
void FilesModel::remove(const QString &key) { auto l = list.rows(); l.removeIf([&](const RowList::Row &r) { return r.key == key; }); take(l); }
void FilesModel::clear() { take({}); }
QStringList FilesModel::paths() const { QStringList l; for (const auto &r : list.rows()) l.append(r.values[1].toString()); return l; }
void FilesModel::start()
{
    auto &m = pages->model;
    const auto &s = m.options();
    fileimport::Options o;
    o.library = m.library(); o.lyrics = s.lyrics; o.theme = s.lyricTheme; o.powerPoint = s.powerPoint; o.fills = s.fillsPictures; o.policy = s.filePolicy;
    if (o.lyrics.pairing == LyricOptions::Pairing::Separate) o.lyrics.pairing = LyricOptions::Pairing::Alphabet; // a file holds one text
    pages->job(u"files"_s)->run(u"Reading"_s, [l = paths(), o, c = m.context, shelf = &m.shelf](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> { return fileimport::run(l, o, c, shelf, sign, p); },
                                [this](const Report &r) { if (!r.cancelled) clear(); });
}

} // namespace amvon
