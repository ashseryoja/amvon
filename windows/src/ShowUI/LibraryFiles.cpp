#include "LibraryFiles.h"
#include "Render/EmptySlide.h"
#include "RunningOrder.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>

namespace amvon {

static bool fail(QString *error, const QString &words) { if (error) *error = words; return false; }
static QString baseName(const QString &path) { return QFileInfo(path).completeBaseName(); }
static QString taken(const QString &n) { return QStringLiteral("There is already something called “%1” there. Choose another name.").arg(n); }
/// A virus scanner or the search index may hold a fresh file for a moment.
template<class F> static bool patiently(F f) { for (int i = 0; i < 6; ++i) { if (f()) return true; QThread::msleep(40); } return false; }

std::optional<QString> LibraryFiles::clean(const QString &name, QString *error)
{
    QString n = name.trimmed();
    while (n.startsWith(u'.')) n.remove(0, 1);
    n = n.trimmed();
    if (n.isEmpty()) { fail(error, QStringLiteral("Type a name first.")); return std::nullopt; }
    return files::safeName(n);
}
PresentationDocument *LibraryFiles::create(const QString &name, const Library &library, const ProSize &size, QString *error)
{
    const auto n = clean(name, error);
    if (!n) return nullptr;
    const QString path = files::freePath(library.path, *n, QStringLiteral(".pro"));
    ProPresentation p(baseName(path), size);
    if (!p.cues.isEmpty()) p.cues[0].setSlide(emptySlide(std::nullopt, size));
    if (const auto &g = context->workspace()->groupColors.items(); !g.isEmpty() && !p.groups.isEmpty()) order::restyle(p.groups[0], g.first());
    return files::write(path, p.encoded(), error) ? context->documents()->document(path, error) : nullptr;
}
/// Writes what waits. False when the file has changes that cannot be saved.
bool LibraryFiles::settle(const QString &path, QString *error)
{
    auto *d = context->documents()->opened(path);
    return !d || d->save() || fail(error, QStringLiteral("“%1” has changes that could not be saved. Open it and choose Reload or Save a copy first.").arg(baseName(path)));
}
std::optional<QString> LibraryFiles::rename(const QString &path, const QString &name, QString *error)
{
    const auto n = clean(name, error);
    if (!n) return std::nullopt;
    const QString to = QFileInfo(path).absolutePath() + u'/' + *n + QStringLiteral(".pro");
    if (QFileInfo(to).fileName() == QFileInfo(path).fileName()) return path;
    // Changing only the case of letters is the same file on most disks.
    if (QFileInfo::exists(to) && !files::same(to, path)) { fail(error, taken(*n)); return std::nullopt; }
    auto *d = context->documents()->document(path, error);
    if (!d) return std::nullopt;
    d->edit(QStringLiteral("Rename"), [&](ProPresentation &p) { p.setName(*n); });
    return relocate(path, to, error) ? std::optional(to) : std::nullopt;
}
std::optional<QString> LibraryFiles::move(const QString &path, const Library &library, QString *error)
{
    const QString to = files::standard(library.path) + u'/' + QFileInfo(path).fileName();
    if (files::same(to, path)) return path;
    if (QFileInfo::exists(to)) { fail(error, taken(baseName(path))); return std::nullopt; }
    return relocate(path, to, error) ? std::optional(to) : std::nullopt;
}
std::optional<QString> LibraryFiles::duplicate(const QString &path, const std::optional<Library> &library, QString *error)
{
    if (auto *d = context->documents()->opened(path)) d->save();
    const QString base = baseName(path), to = files::freePath(library ? library->path : QFileInfo(path).absolutePath(), library ? base : base + QStringLiteral(" copy"), QStringLiteral(".pro"));
    const auto data = files::read(path);
    if (!data) { fail(error, QStringLiteral("“%1” could not be read.").arg(base)); return std::nullopt; }
    auto p = ProPresentation::parse(*data);
    if (!p) { fail(error, QStringLiteral("“%1” is not a presentation, or the file is damaged.").arg(base)); return std::nullopt; }
    p->setId(newProID());
    p->setName(baseName(to));
    return files::write(to, p->encoded(), error) ? std::optional(to) : std::nullopt;
}
PresentationDocument *LibraryFiles::saveCopy(PresentationDocument *d, QString *error)
{
    ProPresentation p = d->content();
    const QString to = files::freePath(QFileInfo(d->path()).absolutePath(), d->name() + QStringLiteral(" copy"), QStringLiteral(".pro"));
    p.setId(newProID());
    p.setName(baseName(to));
    return files::write(to, p.encoded(), error) ? context->documents()->document(to, error) : nullptr;
}
bool LibraryFiles::trash(const QStringList &paths, QString *error, QStringList *where)
{
    for (const auto &path : paths) {
        if (auto *d = context->documents()->opened(path)) d->save();
        QString there;
        if (!patiently([&] { return !QFileInfo::exists(path) || QFile::moveToTrash(path, &there); })) return fail(error, QStringLiteral("“%1” could not be moved to the Recycle Bin. This drive may not have one. Nothing was deleted.").arg(baseName(path)));
        context->documents()->close(path);
        if (where) where->append(there);
    }
    return true;
}
bool LibraryFiles::relocate(const QString &from, const QString &to, QString *error)
{
    if (!settle(from, error)) return false;
    QString why;
    // Between two disks Qt copies the file and then removes the old one.
    if (!patiently([&] { QFile f(from); const bool ok = f.rename(to); if (!ok) why = f.errorString(); return ok; })) return fail(error, QStringLiteral("“%1” could not be moved. %2").arg(baseName(from), why));
    follow(from, to);
    return true;
}
void LibraryFiles::follow(const QString &from, const QString &to)
{
    auto *docs = context->documents();
    auto *old = docs->opened(from);
    const bool wasOpen = old, wasCurrent = old && docs->current() == old;
    const QString was = old ? old->path() : files::standard(from), now = files::standard(to), before = baseName(from);
    const auto arrangement = old ? old->arrangement() : std::optional<QString>();
    context->workspace()->playlists.edit([&](QList<Playlist> &lists) {
        for (auto &l : lists) for (auto &i : l.items) {
            if (i.content.kind != PlaylistItem::Content::Kind::Presentation || !files::same(i.content.path, from)) continue;
            if (i.name == before) i.name = baseName(to);
            i.content.path = now;
        }
    });
    auto *live = context->live();
    const bool onAir = live->slide() && files::same(live->slide()->document, was), announced = live->announcement() && files::same(live->announcement()->document, was);
    docs->close(from);
    if (!wasOpen) return;
    auto *fresh = docs->document(to);
    if (!fresh) return;
    fresh->setArrangement(arrangement);
    if (onAir) { auto s = *live->slide(); s.document = fresh->path(); live->setSlide(s); }
    if (announced) { auto s = *live->announcement(); s.document = fresh->path(); live->setAnnouncement(s); }
    if (wasCurrent) docs->setCurrent(fresh);
}

// MARK: Libraries
std::optional<Library> LibraryFiles::createLibrary(const QString &name, QString *error)
{
    const auto n = clean(name, error);
    if (!n) return std::nullopt;
    const QString path = context->workspace()->librariesPath() + u'/' + *n;
    if (QFileInfo::exists(path)) { fail(error, taken(*n)); return std::nullopt; }
    if (!QDir().mkpath(path)) { fail(error, QStringLiteral("The folder “%1” could not be made.").arg(*n)); return std::nullopt; }
    context->workspace()->reloadLibraries();
    return Library{*n, QFileInfo(path).absoluteFilePath(), false};
}
void LibraryFiles::addExternal(const QString &path)
{
    auto *ws = context->workspace();
    const QString p = files::standard(path);
    bool there = false;
    for (const auto &x : ws->externalLibraries.items()) there |= files::same(x, p);
    for (const auto &l : ws->libraries()) there |= files::same(l.path, p);
    if (!there) ws->externalLibraries.edit([&](QStringList &l) { l.append(p); });
    ws->reloadLibraries();
}
void LibraryFiles::removeExternal(const Library &l)
{
    context->workspace()->externalLibraries.edit([&](QStringList &all) { all.removeIf([&](const QString &p) { return files::same(p, l.path); }); });
    context->workspace()->reloadLibraries();
}
std::optional<Library> LibraryFiles::renameLibrary(const Library &l, const QString &name, QString *error)
{
    const auto n = clean(name, error);
    if (!n) return std::nullopt;
    if (*n == l.name) return l;
    const QString to = QFileInfo(l.path).absolutePath() + u'/' + *n;
    if (QFileInfo::exists(to) && !files::same(to, l.path)) { fail(error, taken(*n)); return std::nullopt; }
    const auto all = context->workspace()->presentations(l);
    for (const auto &f : all) if (!settle(f, error)) return std::nullopt;
    if (letGo) letGo();
    if (!patiently([&] { return QDir().rename(l.path, to); })) { fail(error, QStringLiteral("The folder “%1” could not be renamed. Another program may be using it.").arg(l.name)); return std::nullopt; }
    for (const auto &f : all) follow(f, to + u'/' + QFileInfo(f).fileName());
    context->workspace()->reloadLibraries();
    return Library{*n, to, l.isExternal};
}
bool LibraryFiles::trashLibrary(const Library &l, QString *error)
{
    const auto all = context->workspace()->presentations(l);
    for (const auto &f : all) if (auto *d = context->documents()->opened(f)) d->save();
    if (letGo) letGo();
    if (!patiently([&] { return QFile::moveToTrash(l.path); })) return fail(error, QStringLiteral("The folder “%1” could not be moved to the Recycle Bin. This drive may not have one. Nothing was deleted.").arg(l.name));
    for (const auto &f : all) context->documents()->close(f);
    context->workspace()->reloadLibraries();
    return true;
}

} // namespace amvon
