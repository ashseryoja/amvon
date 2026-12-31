#include "Documents.h"
#include <QDateTime>
#include <QFileInfo>

namespace amvon {

PresentationDocument::PresentationDocument(const QString &path, const QString &backups, QObject *parent) : QObject(parent), file(path), backups(backups)
{
    pending.setSingleShot(true);
    pending.setInterval(800);
    connect(&pending, &QTimer::timeout, this, &PresentationDocument::save);
}
PresentationDocument *PresentationDocument::open(const QString &path, const QString &backups, QObject *parent, QString *error)
{
    const auto data = files::read(path);
    if (!data) { if (error) *error = QStringLiteral("The file could not be read."); return nullptr; }
    auto content = ProPresentation::parse(*data);
    if (!content) { if (error) *error = QStringLiteral("This is not a presentation, or the file is damaged."); return nullptr; }
    auto *d = new PresentationDocument(path, backups, parent);
    d->onDisk = *data;
    d->current = std::move(*content);
    return d;
}
QString PresentationDocument::name() const { return QFileInfo(file).completeBaseName(); }
void PresentationDocument::edit(const QString &name, const std::function<void(ProPresentation &)> &change)
{
    ProPresentation next = current;
    change(next);
    if (next == current) return;
    undone.append({current, name, UndoHub::turn()});
    if (undone.size() > 200) undone.removeFirst();
    redone.clear();
    apply(next);
}
void PresentationDocument::undo() { if (undone.isEmpty()) return; const auto v = undone.takeLast(); redone.append({current, v.name, UndoHub::turn()}); apply(v.content); }
void PresentationDocument::redo() { if (redone.isEmpty()) return; const auto v = redone.takeLast(); undone.append({current, v.name, UndoHub::turn()}); apply(v.content); }
void PresentationDocument::apply(const ProPresentation &next) { current = next; steps.reset(); pending.start(); emit contentChanged(); emit undoChanged(); }
void PresentationDocument::setArrangement(const std::optional<QString> &a) { if (a == followed) return; followed = a; steps.reset(); emit arrangementChanged(); }
const QList<ProPresentation::Step> &PresentationDocument::sequence() const { if (!steps) steps = current.sequence(followed); return *steps; }
int PresentationDocument::place(const QString &cue, std::optional<int> position) const
{
    const auto &all = sequence();
    if (position && *position >= 0 && *position < all.size() && sameID(all[*position].cue.id(), cue)) return *position;
    for (qsizetype i = 0; i < all.size(); ++i) if (sameID(all[i].cue.id(), cue)) return int(i);
    return -1;
}
void PresentationDocument::setError(const QString &e) { if (e == problem) return; problem = e; emit errorChanged(); }
void PresentationDocument::pickUpOutsideChange()
{
    if (hasUnsavedChanges()) return;
    const auto now = files::read(file);
    if (now && *now != onDisk) reloadFromDisk();
}
bool PresentationDocument::save() { setError(trySave()); return problem.isEmpty(); }
QString PresentationDocument::trySave()
{
    pending.stop();
    const QByteArray data = current.encoded();
    if (data == onDisk) return {};
    const auto check = ProPresentation::parse(data);
    if (!check || !(*check == current)) return QStringLiteral("“%1” could not be verified after saving. The previous version was kept.").arg(QFileInfo(file).fileName());
    if (const auto now = files::read(file); now && *now != onDisk) return QStringLiteral("“%1” was changed by another program. Reload it or save a copy.").arg(name());
    QString problem;
    if (!hasBackup) {
        const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH-mm-ssZ"));
        if (!files::write(backups + u'/' + files::safeName(name() + u' ' + stamp) + QStringLiteral(".pro"), onDisk, &problem)) return problem;
        hasBackup = true;
    }
    if (!files::write(file, data, &problem)) return problem;
    onDisk = data;
    return {};
}
bool PresentationDocument::reloadFromDisk()
{
    const auto data = files::read(file);
    auto content = data ? ProPresentation::parse(*data) : std::nullopt;
    if (!content) return false;
    pending.stop();
    onDisk = *data;
    current = std::move(*content);
    steps.reset(); undone.clear(); redone.clear();
    setError({});
    emit contentChanged();
    emit undoChanged();
    return true;
}

PresentationDocument *DocumentStore::opened(const QString &path) const { return open.value(key(path)); }
PresentationDocument *DocumentStore::document(const QString &path, QString *error)
{
    if (auto *d = opened(path)) return d;
    auto *d = PresentationDocument::open(files::standard(path), ws->backupsPath(), this, error);
    if (!d) return nullptr;
    open.insert(key(path), d);
    connect(d, &PresentationDocument::errorChanged, this, [this, d] { if (!d->error().isEmpty()) emit failed(d, d->error()); });
    emit openChanged();
    return d;
}
PresentationDocument *DocumentStore::create(const QString &name, const Library &library, QString *error)
{
    const QString path = files::freePath(library.path, name, QStringLiteral(".pro"));
    if (!files::write(path, ProPresentation(QFileInfo(path).completeBaseName()).encoded(), error)) return nullptr;
    return document(path, error);
}
void DocumentStore::close(const QString &path)
{
    auto *d = open.take(key(path));
    if (!d) return;
    d->discard();
    if (shown == d) setCurrent(nullptr);
    d->deleteLater();
    emit openChanged();
}
QList<PresentationDocument *> DocumentStore::saveAll() { QList<PresentationDocument *> lost; for (auto *d : std::as_const(open)) if (!d->save()) lost.append(d); return lost; }
void DocumentStore::setCurrent(PresentationDocument *d) { if (d == shown) return; shown = d; emit currentChanged(); }

} // namespace amvon
