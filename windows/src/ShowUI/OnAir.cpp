#include "OnAir.h"
#include "Render/ElementStyle.h"
#include <QFileInfo>

namespace amvon {

OnAir::OnAir(AppContext *c, SlideList *s, const OptionsModel *o, QObject *parent) : QObject(parent), context(c), slides(s), options(o)
{
    connect(c->live(), &LiveState::slideChanged, this, &OnAir::follow);
    connect(c->live(), &LiveState::announcementChanged, this, &OnAir::follow);
}
QString OnAir::elsewhereName() const { return other.isEmpty() ? QString() : QFileInfo(other).completeBaseName(); }
void OnAir::goThere() { if (auto *d = other.isEmpty() ? nullptr : context->documents()->document(other)) context->documents()->setCurrent(d); }

QString OnAir::find(const std::optional<LiveSlide> &s) const
{
    if (!s || !slides->document() || s->document != slides->document()->path()) return {};
    const auto &entries = slides->list();
    const QString k = keyOf(s->cueID);
    if (s->index >= 0 && s->index < entries.size() && entries[s->index].info->key == k) return entries[s->index].id;
    const SlideEntry *best = nullptr;
    for (const auto &e : entries) if (e.info->key == k && (!best || qAbs(e.position - s->index) < qAbs(best->position - s->index))) best = &e;
    return best ? best->id : QString();
}
void OnAir::follow()
{
    const auto *l = context->live();
    const QString file = slides->document() ? slides->document()->path() : QString();
    const QString now = find(l->slide()), nowOver = find(l->announcement());
    const QString elsewhere = l->slide() && !l->slide()->document.isEmpty() && l->slide()->document != file ? l->slide()->document : QString();
    const QString path = l->announcement() ? l->announcement()->document : QString();
    const QString before = currentID();
    const bool isNew = now != live, isNewOver = nowOver != announced;
    live = now;
    announced = nowOver;
    slides->setOnAir(live, announced);
    if (isNew && !now.isEmpty()) emit reveal(slides->rowOf(now));
    if (isNewOver && slides->announces() && !nowOver.isEmpty()) emit reveal(slides->rowOf(nowOver));
    if (elsewhere != other) { other = elsewhere; emit elsewhereChanged(); }
    if (path != over) { over = path; emit announcedPathChanged(); }
    emit moved(before, currentID());
    if (isNew || isNewOver) emit changed();
    watch();
}

// MARK: Edited while on air
void OnAir::watch()
{
    QSet<QString> files;
    QList<PresentationDocument *> docs;
    for (const auto *s : {&context->live()->slide(), &context->live()->announcement()})
        if (*s && !(*s)->document.isEmpty()) if (auto *d = context->documents()->opened((*s)->document); d && !docs.contains(d)) { docs.append(d); files.insert(d->path()); }
    if (files == watched) return;
    watched = files;
    for (const auto &c : std::as_const(links)) disconnect(c);
    links.clear();
    for (auto *d : docs) links << connect(d, &PresentationDocument::contentChanged, this, [this, d] { reconcile(d); }) << connect(d, &PresentationDocument::arrangementChanged, this, [this, d] { reconcile(d); })
                               << connect(d, &QObject::destroyed, this, [this] { watched.clear(); });
}
void OnAir::reconcile(PresentationDocument *d) { reconcile(d, false); reconcile(d, true); }
static std::optional<WireMessage> cutRecord() { ProSlide s(ProSize{16, 9}); setTransition(s, Transition{Transition::Kind::Cut, 0}); return s.raw.message(5).value_or(WireMessage()); }
void OnAir::reconcile(PresentationDocument *d, bool announcement)
{
    auto *l = context->live();
    const auto &was = announcement ? l->announcement() : l->slide();
    if (!was || was->document != d->path()) return;
    LiveSlide s = *was;
    const auto &seq = d->sequence();
    const QString key = keyOf(s.cueID);
    int at = -1;
    for (int i = 0; i < seq.size(); ++i) if (keyOf(seq[i].cue.id()) == key && (at < 0 || qAbs(i - s.index) < qAbs(at - s.index))) at = i;
    if (at < 0) return;
    s.index = at;
    s.total = int(seq.size());
    s.groupName = seq[at].group.name();
    s.next.reset();
    s.nextFits = false;
    for (int i = at + 1; i < seq.size(); ++i) if (seq[i].cue.isEnabled()) { s.next = seq[i].cue.slide(); s.nextFits = d->content().isScripture(seq[i].cue); break; }
    if (options->updatesLive()) if (auto now = seq[at].cue.slide()) {
        // What is on air may carry the presentation's transition; that alone is no change.
        now->raw.setMessage(5, s.slide.raw.message(5));
        if (!(*now == s.slide)) { static const auto cut = cutRecord(); now->raw.setMessage(5, cut); s.slide = *now; s.stamp = QUuid::createUuid(); }
    }
    if (announcement) l->setAnnouncement(s); else l->setSlide(s);
}

} // namespace amvon
