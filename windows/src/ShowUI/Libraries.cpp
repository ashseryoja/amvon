#include "Libraries.h"
#include "Core/Desktop.h"
#include <QFileInfo>
#include <QPointer>
#include <algorithm>

namespace amvon {

static QString baseName(const QString &path) { return QFileInfo(path).completeBaseName(); }
const Library *Libraries::find(const QString &path) const { for (const auto &l : all()) if (files::same(l.path, path)) return &l; return nullptr; }
const Library *Libraries::home() const { for (const auto &l : all()) if (!l.isExternal) return &l; return all().isEmpty() ? nullptr : &all().first(); }

// MARK: Presentations
void Libraries::attempt(const std::function<bool(QString *)> &f)
{
    QString error;
    if (!f(&error)) questions->report(error);
    emit changed();
}
void Libraries::newPresentation() { if (!all().isEmpty()) questions->present(Sheet::newPresentation()); }
void Libraries::create(const QString &name, const QString &library, const QSizeF &size)
{
    const auto *to = find(library);
    if (!to) to = home();
    if (!to) return;
    const Library l = *to;
    questions->dismiss();
    attempt([&](QString *error) {
        auto *d = files.create(name, l, {size.width(), size.height()}, error);
        if (d) emit created(d);
        return d != nullptr;
    });
}
void Libraries::rename(const QString &path)
{
    questions->present(Sheet::ask(QStringLiteral("Rename presentation"), baseName(path), QStringLiteral("Rename"), [this, path](const QString &n) {
        attempt([&](QString *error) { const auto to = files.rename(path, n, error); if (to) emit renamed(*to); return to.has_value(); });
    }));
}
void Libraries::duplicate(const QStringList &paths)
{
    // The copies lie right behind their originals, which stay chosen and open.
    QStringList made;
    attempt([&](QString *error) { return std::all_of(paths.begin(), paths.end(), [&](const QString &p) { const auto to = files.duplicate(p, {}, error); if (to) made.append(*to); return to.has_value(); }); });
    emit added(made);
}
void Libraries::move(const QStringList &paths, const Library &l) { attempt([&](QString *error) { return std::all_of(paths.begin(), paths.end(), [&](const QString &p) { return files.move(p, l, error).has_value(); }); }); }
void Libraries::bring(const QStringList &paths, const Library &l)
{
    const Library to = l;
    QStringList made;
    attempt([&](QString *error) {
        for (const auto &p : paths) {
            if (!p.endsWith(QStringLiteral(".pro"), Qt::CaseInsensitive)) continue;
            const auto path = find(QFileInfo(p).absolutePath()) ? files.move(p, to, error) : files.duplicate(p, to, error);
            if (!path) return false;
            made.append(*path);
        }
        return true;
    });
    emit added(made);
}
void Libraries::trash(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    const bool one = paths.size() == 1;
    const auto &s = context->live()->slide();
    const bool onAir = s && std::any_of(paths.begin(), paths.end(), [&](const QString &p) { return files::same(p, s->document); });
    const QString it = one ? QStringLiteral("it") : QStringLiteral("them");
    questions->present(Sheet::sure(one ? QStringLiteral("Move “%1” to the Recycle Bin?").arg(baseName(paths.first())) : QStringLiteral("Move %1 presentations to the Recycle Bin?").arg(paths.size()),
                              (onAir ? QStringLiteral("It is on air now. ") : QString()) + QStringLiteral("You can put %1 back from the Recycle Bin. Playlists that use %1 will show a missing file.").arg(it), QStringLiteral("Move to Recycle Bin"),
                              [this, paths] { attempt([&](QString *error) { return files.trash(paths, error); }); }));
}
void Libraries::newLibrary()
{
    questions->present(Sheet::ask(QStringLiteral("New library"), {}, QStringLiteral("Create"), [this](const QString &n) { attempt([&](QString *error) { const auto l = files.createLibrary(n, error); if (l) emit wanted(l->path); return l.has_value(); }); },
                             QStringLiteral("A library is a folder of presentations.")));
}
void Libraries::addFolder()
{
    desktop::Choice c;
    c.title = QStringLiteral("Choose a folder with .pro presentations. It stays where it is."); c.button = QStringLiteral("Add"); c.folder = true;
    desktop::choose(c, [self = QPointer(this)](const QStringList &paths) {
        if (self) self->attempt([&](QString *) { self->files.addExternal(paths.first()); emit self->wanted(paths.first()); return true; });
    });
}
void Libraries::rename(const Library &l)
{
    questions->present(Sheet::ask(QStringLiteral("Rename library"), l.name, QStringLiteral("Rename"), [this, l](const QString &n) { attempt([&](QString *error) { const auto fresh = files.renameLibrary(l, n, error); if (fresh) emit wanted(fresh->path); return fresh.has_value(); }); }));
}
void Libraries::remove(const Library &l)
{
    if (l.isExternal) {
        questions->present(Sheet::sure(QStringLiteral("Remove “%1” from Amvon?").arg(l.name), QStringLiteral("The folder and its files stay on disk."), QStringLiteral("Remove"), [this, l] { attempt([&](QString *) { files.removeExternal(l); return true; }); }));
        return;
    }
    const auto n = context->workspace()->presentations(l).size();
    questions->present(Sheet::sure(QStringLiteral("Move library “%1” to the Recycle Bin?").arg(l.name), n == 0 ? QStringLiteral("It is empty.") : QStringLiteral("%1 presentation%2 will move with it. You can put the folder back from the Recycle Bin.").arg(n).arg(n == 1 ? QString() : QStringLiteral("s")),
                              QStringLiteral("Move to Recycle Bin"), [this, l] { attempt([&](QString *error) { return files.trashLibrary(l, error); }); }));
}

} // namespace amvon
