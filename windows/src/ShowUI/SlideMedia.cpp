#include "SlideMedia.h"
#include "Core/Desktop.h"
#include "Core/MediaFiles.h"
#include <QPointer>
#include <algorithm>

namespace amvon {

QString SlideMedia::here(const QString &path) const { return context->resolve(QUrl::fromLocalFile(path)).value_or(path); }
ProAction SlideMedia::start(const MediaItem &m) const { return actions::startMedia(m, mediafiles::size(m).value_or(options->now().slideSize)); }

QList<MediaItem> SlideMedia::of(const Cues &ids) const
{
    QList<MediaItem> out;
    for (const auto &e : slides->list()) {
        if (!ids.contains(e.cueID())) continue;
        for (const auto &a : e.info->cue.actions())
            if (const auto i = actions::mediaItem(a); i && std::none_of(out.begin(), out.end(), [&](const MediaItem &o) { return o.kind == i->kind; })) out.append(binItem(i->path).value_or(*i));
    }
    return out;
}
static UndoHub::Step nothing(const QString &name) { return {name, [name] { return nothing(name); }}; }
/// Takes the last change of a presentation back, or makes it again, along with a change of the lists. Not when it was taken back already, for example in the editor.
static UndoHub::Step along(const QString &name, PresentationDocument *d, bool isBack)
{
    const auto turnOf = [](const PresentationDocument *x, bool back) { return back ? x->undoTurn() : x->redoTurn(); };
    return {name, [name, isBack, turnOf, turn = turnOf(d, isBack), doc = QPointer(d)]() -> UndoHub::Step {
        if (!doc) return nothing(name);
        if (turnOf(doc, isBack) == turn) { if (isBack) doc->undo(); else doc->redo(); }
        return along(name, doc, !isBack);
    }};
}
void SlideMedia::change(MediaItem::Kind kind, const Cues &ids, const std::function<void(MediaItem &)> &f)
{
    auto *doc = slides->document();
    if (!doc) return;
    const auto before = doc->undoTurn();
    const QString name = QStringLiteral("Change media");
    QSet<QString> paths;
    slides->edit(name, [&](ProPresentation &p) {
        order::change(p, ids, [&](ProCue &c) {
            auto l = c.actions();
            for (auto &a : l) if (auto i = actions::mediaItem(a); i && i->kind == kind) { paths.insert(i->path); f(*i); actions::writeMediaChoices(a, *i); }
            c.setActions(l);
        });
    });
    context->undo()->step([&] { if (changeBin(paths, f) && doc->undoTurn() != before) context->undo()->add(along(name, doc, true)); });
}
bool SlideMedia::attach(const QList<MediaItem> &items, const QString &id)
{
    const auto *first = slides->entry(id);
    if (!first || items.isEmpty()) return false;
    const auto &l = slides->list();
    QStringList cues;
    for (int i = first->position; i < l.size(); ++i) if (const auto c = l[i].cueID(); !cues.contains(c, Qt::CaseInsensitive)) cues.append(c);
    QList<std::pair<QString, ProAction>> pairs;
    for (int i = 0; i < qMin(cues.size(), items.size()); ++i) pairs.append({cues[i], start(items[i])});
    slides->edit(QStringLiteral("Attach media"), [&](ProPresentation &p) { for (const auto &[cue, a] : pairs) order::change(p, {cue}, [&](ProCue &c) { order::addAction(c, a); }); });
    return true;
}
void SlideMedia::choose(const Cues &ids)
{
    desktop::choose(mediafiles::choice(QStringLiteral("Add to the slide"), QStringLiteral("Add"), mediafiles::all), [self = QPointer(this), ids](const QStringList &files) {
        const auto m = self ? mediafiles::item(files.first()) : std::nullopt;
        if (m) self->changes->add(QList<ProAction>{self->start(*m)}, ids);
    });
}

// MARK: The bins
std::optional<MediaItem> SlideMedia::binItem(const QString &path) const
{
    const QString p = here(path);
    for (const auto &l : context->workspace()->media.items()) if (!l.dj) for (const auto &i : l.items) if (files::same(i.path, path) || files::same(i.path, p)) return i;
    return std::nullopt;
}
bool SlideMedia::changeBin(const QSet<QString> &paths, const std::function<void(MediaItem &)> &f)
{
    QSet<QString> all;
    for (const auto &p : paths) { all.insert(files::standard(p).toLower()); all.insert(files::standard(here(p)).toLower()); }
    auto has = [&](const MediaItem &i) { return all.contains(files::standard(i.path).toLower()); };
    QStringList names(paths.begin(), paths.end());
    names.sort();
    auto &bin = context->workspace()->media;
    const auto was = bin.items();
    bin.edit(QStringLiteral("Change media"), *context->undo(), [&](QList<MediaPlaylist> &lists) { for (auto &l : lists) if (!l.dj) for (auto &i : l.items) if (has(i)) f(i); }, names.join(u'|'));
    auto *l = context->live();
    if (auto m = l->media(); m && has(m->item)) { f(m->item); l->setMedia(m); }
    if (auto m = l->announcementMedia(); m && has(m->item)) { f(m->item); l->setAnnouncementMedia(m); }
    if (auto m = l->audio(); m && has(m->item)) { f(m->item); l->setAudio(m); }
    return bin.items() != was;
}

} // namespace amvon
