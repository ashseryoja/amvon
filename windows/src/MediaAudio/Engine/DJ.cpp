#include "DJ.h"
#include "MediaEngine.h"

namespace amvon {

using Ending = DJRules::Ending;

const MediaPlaylist *DJ::list(const QUuid &id) const { const auto *p = id.isNull() ? nullptr : engine->library.playlist(id); return p && p->dj ? p : nullptr; }
std::optional<DJRules> DJ::rules() const { const auto *l = list(now); return l ? l->dj : std::nullopt; }
bool DJ::isAlive() const { const auto s = engine->sound(); return s && s->phase() != MediaPlayback::Phase::Failed && s->phase() != MediaPlayback::Phase::Ended; }

// MARK: What the keys and buttons do

bool DJ::press(const QUuid &id)
{
    const auto *l = list(id);
    if (!l) return false;
    const auto r = *l->dj;
    if (now == id && isAlive()) {
        if (engine->sound()->phase() == MediaPlayback::Phase::Paused) return engine->perform({PlaybackAction::Kind::Play, 0}, OutputLayer::Audio);
        if (r.again == DJRules::Again::Another) return start(id);
        if (r.ending == Ending::Back) goBack(); else stop();
        return true;
    }
    if (waits && waits->playlist == id) { goBack(); return true; }
    return start(id);
}
bool DJ::start(const QUuid &id, const QUuid &track)
{
    const auto *found = list(id);
    if (!found) return false;
    const MediaPlaylist l = *found;
    const auto r = *l.dj;
    broken.clear();
    remember();
    const auto item = [&](const QUuid &t) -> std::optional<MediaItem> { for (const auto &i : l.items) if (i.id == t) return i; return std::nullopt; };
    std::optional<std::pair<QUuid, double>> place;
    if (track.isNull() && r.resumes && places.contains(id)) place = places[id];
    if (place) { const auto i = item(place->first); if (!i || engine->catalog.isMissing(*i)) place.reset(); }
    // A playlist that plays on in order starts at the top; the others go on to the track after the last one.
    const QUuid after = r.ending == Ending::Next && !l.shuffles.value_or(false) ? QUuid() : last.value(id);
    auto t = item(!track.isNull() ? track : place ? place->first : QUuid());
    if (!t) t = engine->library.pick(l, after, {}, true);
    if (!t) {
        if (l.items.isEmpty()) engine->post(QStringLiteral("“%1” has no tracks yet.").arg(l.name));
        else engine->post(QStringLiteral("“%1” cannot play: its files were not found.").arg(l.name), true, QStringLiteral("Find files…"), [e = QPointer(engine)] { if (e) e->locateAll(); });
        return true;
    }
    // Only what plays on by itself comes back: one interruption after another returns to the music before the first.
    const bool interrupts = r.ending == Ending::Back, holds = interrupts && !waits && isAlive() && now != id;
    Plan p;
    p.fadeOut = r.fade; p.fadeIn = r.ending == Ending::Next ? r.fade : 0; p.holds = holds;
    if (place) p.place = place->second;
    begin(*t, l.id, p, interrupts);
    return true;
}
void DJ::step(int d)
{
    const auto *found = list(now);
    if (!found) return;
    const MediaPlaylist l = *found;
    broken.clear();
    Plan p;
    p.fadeOut = l.dj->fade;
    if (d < 0) {
        std::optional<MediaItem> t;
        if (history.size() > 1) for (const auto &i : l.items) if (i.id == history[history.size() - 2]) t = i;
        if (!t) { if (const auto s = engine->sound()) s->seek(s->inPoint()); return; }
        history.resize(history.size() - 2);
        begin(*t, l.id, p, true);
    } else if (const auto t = engine->library.pick(l, last.value(l.id), {}, true)) begin(*t, l.id, p, true);
}
void DJ::goBack(std::optional<double> fadeOut)
{
    if (!waits) { stop(fadeOut); return; }
    const Held h = *waits;
    const auto r = rules();
    const double fade = r ? r->fade : 1;
    waits.reset(); history.clear();
    if (h.playback->phase() == MediaPlayback::Phase::Ended || h.playback->phase() == MediaPlayback::Phase::Failed) {
        // It reached its end while it was fading away: its playlist simply goes on.
        engine->drop(h.playback);
        const auto *l = list(h.playlist);
        const auto next = h.plays && l ? engine->library.pick(*l, last.value(l->id), {}, l->repeats.value_or(false)) : std::nullopt;
        if (!next) { stop(fadeOut); return; }
        Plan p;
        p.fadeOut = fadeOut.value_or(fade); p.fadeIn = fade;
        begin(*next, l->id, p, false);
        return;
    }
    const auto *known = engine->library.item(h.playback->item().id);
    MediaItem i = known ? *known : h.playback->item();
    i.path = h.playback->item().path;
    LiveMedia m{i};
    m.stamp = h.playback->stamp;
    now = h.playlist;
    Plan p;
    p.stamp = m.stamp; p.fadeOut = fadeOut.value_or(fade); p.fadeIn = fade; p.returning = h.playback; p.plays = h.plays;
    change(m, p);
    emit changed();
}
void DJ::stop(std::optional<double> fadeOut)
{
    if (!engine->sound() && !waits) return;
    remember();
    const auto r = rules();
    Plan p;
    p.fadeOut = fadeOut ? *fadeOut : r ? r->fade : engine->settings.value().fadeOut;
    letGo();
    now = {}; history.clear();
    change(std::nullopt, p);
    emit changed();
}

// MARK: What the engine asks

std::optional<DJ::Plan> DJ::plan(const std::optional<LiveMedia> &next)
{
    if (expected && expected->stamp == (next ? next->stamp : QUuid())) return expected;
    remember();
    letGo();
    history.clear();
    if (!now.isNull()) { now = {}; emit changed(); }
    return std::nullopt;
}
void DJ::prepare(MediaPlayback &p, const Plan &plan)
{
    const auto r = rules();
    if (!r) return;
    p.setLevel(r->volume); p.setFollows(PlaybackMode::Next); p.setLongest(r->longest);
    p.lead = [this, q = &p] {
        const auto r = rules();
        if (!r) return 0.0;
        // The end sounds like the beginning: while the track fades away, the music that waits is already coming back.
        return r->ending == Ending::Next ? r->crossfade : q->isCut() || (r->ending == Ending::Back && waits && waits->plays) ? r->fade : 0.0;
    };
    if (plan.place) p.seek(*plan.place);
}
bool DJ::ended(MediaPlayback &p, bool early)
{
    const auto *found = list(now);
    const auto r = rules();
    if (found && r->ending == Ending::Next) {
        const MediaPlaylist l = *found;
        if (const auto t = engine->library.pick(l, p.item().id, {}, l.repeats.value_or(false))) {
            Plan q;
            q.fadeOut = q.fadeIn = r->crossfade;
            begin(*t, l.id, q, true);
            return true;
        }
        if (early) return false;
    }
    // A short track gives less time than the fade takes, and must be silent before its file is over.
    if (early) { goBack(std::min(r ? r->fade : 1, p.remaining().value_or(0))); return true; }
    // Changing what is on air while the player reports its end would come too early for it.
    QMetaObject::invokeMethod(this, [this, q = &p] { if (engine->sound().get() == q) goBack(0); }, Qt::QueuedConnection);
    return false;
}
void DJ::changedPhase(MediaPlayback &p)
{
    if (p.phase() == MediaPlayback::Phase::Playing) broken.clear();
    if (p.phase() != MediaPlayback::Phase::Failed || now.isNull()) return;
    broken.insert(p.item().id);
    QMetaObject::invokeMethod(this, [this, q = &p, id = p.item().id] {
        const auto *found = list(now);
        if (engine->sound().get() != q || !found) return;
        const MediaPlaylist l = *found;
        if (const auto t = engine->library.pick(l, id, broken, true)) { Plan x; x.fadeIn = l.dj->ending == Ending::Next ? l.dj->fade : 0; begin(*t, l.id, x, true); }
        else goBack(0);
    }, Qt::QueuedConnection);
}
void DJ::listsChanged()
{
    const auto s = engine->sound();
    if (const auto r = rules(); s && r) { s->setLevel(r->volume); s->setLongest(r->longest); }
    if (!waits) return;
    if (const auto *l = list(waits->playlist)) { waits->playback->setLevel(l->dj->volume); waits->playback->setLongest(l->dj->longest); }
    if (const auto *k = engine->library.item(waits->playback->item().id)) { MediaItem i = *k; i.path = waits->playback->item().path; if (i != waits->playback->item()) waits->playback->update(i); }
}

// MARK: Steps

void DJ::begin(const MediaItem &track, const QUuid &playlist, Plan plan, bool keepsHeld)
{
    MediaItem t = track;
    const auto path = engine->catalog.path(t);
    if (!path) {
        engine->post(QStringLiteral("“%1” was not found.").arg(t.name), true, QStringLiteral("Locate…"), [e = QPointer(engine), id = t.id] { if (e) e->locate(id); });
        engine->catalog.refresh({t});
        return;
    }
    t.path = *path;
    if (const auto s = engine->sound(); plan.holds && s) waits = Held{s, now, s->isPlaying()};
    else if (!keepsHeld) letGo();
    if (now != playlist) history.clear();
    history.append(t.id);
    if (history.size() > 50) history.removeFirst();
    engine->library.markPlayed(t.id, playlist);
    last[playlist] = t.id;
    now = playlist;
    const LiveMedia m{t};
    plan.stamp = m.stamp;
    change(m, plan);
    emit changed();
}
void DJ::change(const std::optional<LiveMedia> &m, const Plan &plan)
{
    const auto before = std::exchange(expected, plan);
    engine->context->live()->setAudio(m);
    engine->follow();
    expected = before;
}
void DJ::letGo()
{
    if (!waits) return;
    const Held h = *waits;
    if (!h.playlist.isNull() && h.playback->phase() != MediaPlayback::Phase::Ended) places[h.playlist] = {h.playback->item().id, h.playback->position()};
    waits.reset();
    engine->drop(h.playback);
    emit changed();
}
void DJ::remember() { if (const auto s = engine->sound(); s && !now.isNull() && isAlive()) places[now] = {s->item().id, s->position()}; }

} // namespace amvon
