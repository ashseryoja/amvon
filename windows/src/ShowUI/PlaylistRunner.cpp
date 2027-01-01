#include "PlaylistRunner.h"
#include "Core/Desktop.h"
#include "Core/MediaFiles.h"
#include "Render/LiveValues.h"

namespace amvon {

template<class S> static std::optional<QUuid> stampOf(const S &s) { return s ? std::optional(s->stamp) : std::nullopt; }

PlaylistRunner::PlaylistRunner(AppContext *c, const PlanFiles *f, std::function<bool()> goes, Opener o, QObject *parent) : QObject(parent), context(c), files(f), continues(std::move(goes)), opener(std::move(o))
{
    connect(c, &AppContext::reachedEnd, this, [this](int d) { if (continues()) goOn(d, shown); });
    c->commands()->add([this](const Command &k) {
        const int d = k.kind == Command::Kind::NextSlide ? 1 : k.kind == Command::Kind::PreviousSlide ? -1 : 0;
        if (!d) return false;
        if (auto *a = detoured()) return stepAnnouncement(a, d);
        return between && goOn(d, shown);
    });
}
void PlaylistRunner::play(const PlaylistItem &item, const Place &at)
{
    auto m = mediafiles::item(files->find(item));
    if (!m) { desktop::beep(); return; }
    shown = at;
    between = true;
    detour.reset();
    if (m->kind == MediaItem::Kind::Audio) context->commands()->run(Command::audio(*m));
    else {
        // A clip from the plan is meant to be seen, so the words leave the screen; and it plays once.
        m->isForeground = true;
        m->playback = PlaybackMode::Stop;
        context->commands()->run(Command::clear(OutputLayer::Slide));
        context->commands()->run(Command::media(*m));
    }
    emit changed();
}
PresentationDocument *PlaylistRunner::detoured() const
{
    const auto &a = context->live()->announcement();
    if (!detour || !a || !files::same(a->document, detour->announcement) || stampOf(context->live()->slide()) != detour->over) return nullptr;
    return context->documents()->opened(a->document);
}
bool PlaylistRunner::stepAnnouncement(PresentationDocument *d, int direction)
{
    auto *live = context->live();
    if (direction > 0 && builds::advanceAnnouncement(live)) return true;
    if (context->commands()->step(direction, d, true)) return true;
    const auto last = stampOf(live->announcement());
    if (!continues() || !goOn(direction, announced)) return false;
    if (stampOf(live->announcement()) == last) context->commands()->run(Command::clear(OutputLayer::Announcements));
    return true;
}
bool PlaylistRunner::goOn(int d, const std::optional<Place> &from)
{
    const auto *p = from ? context->workspace()->playlists.find(from->playlist) : nullptr;
    if (!p) return false;
    const Playlist plan = *p;
    int i = -1;
    for (int k = 0; k < plan.items.size(); ++k) if (plan.items[k].id == from->item) i = k;
    if (i < 0) return false;
    for (i += d; i >= 0 && i < plan.items.size(); i += d) {
        const auto &item = plan.items[i];
        const Place at{plan.id, item.id};
        const QString file = files->find(item);
        if (file.isEmpty()) continue;
        if (item.content.kind == PlaylistItem::Content::Kind::Media) { play(item, at); return true; }
        auto *doc = opener(file, at, item.content.arrangement);
        if (!doc) continue;
        const auto seq = doc->sequence();
        int to = -1;
        for (int k = d > 0 ? 0 : int(seq.size()) - 1; k >= 0 && k < seq.size(); k += d) if (seq[k].cue.isEnabled()) { to = k; break; }
        if (to < 0) continue;
        const bool announces = doc->isAnnouncement();
        noteShown(announces);
        if (!context->commands()->show(seq[to].cue.id(), doc, to)) return false;
        detour = announces ? std::optional(Detour{doc->path(), stampOf(context->live()->slide())}) : std::nullopt;
        emit changed();
        return true;
    }
    return false;
}

} // namespace amvon
