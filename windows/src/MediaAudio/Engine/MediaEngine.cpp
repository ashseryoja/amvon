#include "MediaEngine.h"
#include "Core/MediaFiles.h"
#include "Core/System.h"
#include "MediaAudio/Browser/Browser.h"
#include "Core/Desktop.h"
#include <QGuiApplication>
#include <QMediaDevices>
#include <algorithm>
#include <cmath>

namespace amvon {

using Phase = MediaPlayback::Phase;

bool leavesAtEnd(const MediaItem &i) { const auto s = i.settings(); return s.clearsAtEnd && (i.playback != PlaybackMode::Loop || s.loopCount); }

// MARK: Sound cards

SoundOutputs::SoundOutputs() { connect(&watch, &QMediaDevices::audioOutputsChanged, this, [this] { reload(); emit changed(); }); reload(); }
void SoundOutputs::reload()
{
    list.clear();
    for (const auto &d : QMediaDevices::audioOutputs()) list.append({QString::fromUtf8(d.id()), d.description()});
    std::sort(list.begin(), list.end(), [](const Device &a, const Device &b) { return files::before(a.name, b.name); });
    const auto d = QMediaDevices::defaultAudioOutput();
    standard = d.isNull() ? QStringLiteral("None") : d.description();
}

// MARK: Life

MediaItem MediaEngine::browserItem() { MediaItem i(QStringLiteral("Browser"), InputSession::browserPath, MediaItem::Kind::Input); i.id = browserID; i.scaling = MediaScaling::Fit; return i; }

MediaEngine::MediaEngine(AppContext *c, bool silent, const QString &cacheFolder)
    : context(c), settings(c->workspace()), catalog(c, cacheFolder), library(c, &settings, &catalog), mixer(silent), recorder(std::make_unique<Recorder>(c, &mixer)), dj(this), browser(std::make_unique<Browser>(this))
{
    auto *live = c->live();
    recorder->onError = [this](const QString &t) { post(t); };
    recorder->onSaved = [this](const QString &file) { post(QStringLiteral("Recording saved as “%1”.").arg(QFileInfo(file).fileName()), false, desktop::revealTitle(), [file] { desktop::reveal({file}); }); };
    live->setMediaTransition(settings.value().transition);
    for (auto s : {&LiveState::mediaChanged, &LiveState::announcementMediaChanged, &LiveState::audioChanged, &LiveState::videoInputChanged}) connect(live, s, this, &MediaEngine::follow);
    connect(live, &LiveState::transitionsChanged, this, [this] { settings.edit([&](auto &s) { s.transition = context->live()->mediaTransition(); }); });
    connect(&c->workspace()->media, &StoreBase::changed, this, &MediaEngine::binChanged);
    connect(c, &AppContext::didShow, this, [this](PresentationDocument *, const QString &cue) { shown(cue); });
    connect(&settings, &SettingsBox::changed, this, &MediaEngine::applySettings);
    connect(&outputs, &SoundOutputs::changed, this, &MediaEngine::devicesChanged);
    if (qGuiApp) connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) { if (s == Qt::ApplicationActive) catalog.refresh(library.everything()); });
    // An import adds hundreds of files at once; the count of missing ones covers them all, not only those scrolled into view.
    wants.setSingleShot(true); wants.setInterval(200);
    connect(&wants, &QTimer::timeout, this, [this] { for (const auto &i : library.everything()) catalog.want(i); });
    wants.start();
    clock.setTimerType(Qt::PreciseTimer); clock.setInterval(20);
    connect(&clock, &QTimer::timeout, this, &MediaEngine::tick);
    connect(&dj, &DJ::changed, this, &MediaEngine::publish);
    c->commands()->add([self = QPointer(this)](const Command &x) { return self && self->handle(x); });
    follow();
}
MediaEngine::~MediaEngine() { finish(); }
void MediaEngine::finish()
{
    if (isOver) return;
    // Quitting must not cut a recording short.
    recorder->finishNow();
    isOver = true;
    browser->finish();
    settings.save();
    clock.stop(); wants.stop();
    for (const auto &p : audible() + previews) p->stop();
    for (const auto &s : std::as_const(sessions)) s->stop();
    sessions.clear();
    catalog.finish();
    SoundClip::stopReading();
    ReelSource::finishAll();
}
void MediaEngine::post(const QString &text, bool error, const QString &button, std::function<void()> action)
{
    context->ui()->notices()->post(text, error, button, std::move(action));
}
void MediaEngine::inspect(const QUuid &id) { looked = id; emit inspectedChanged(); context->ui()->openWindow(QStringLiteral("media-inspector")); }

// MARK: Commands

void MediaEngine::play(const MediaItem &i)
{
    const bool was = std::exchange(restart, true);
    context->commands()->run(i.kind == MediaItem::Kind::Audio ? Command::audio(i) : i.kind == MediaItem::Kind::Input ? Command::videoInput(i.id) : Command::media(i));
    restart = was;
}
bool MediaEngine::handle(const Command &c)
{
    auto *live = context->live();
    switch (c.kind) {
    case Command::Kind::Media:
    case Command::Kind::Audio: {
        if (!c.item) return false;
        const MediaItem m = *c.item;
        MediaItem r = library.resolved(m);
        if (r.kind == MediaItem::Kind::Input) { live->setVideoInput(r.id); return true; }
        const auto path = catalog.path(r);
        if (!path) {
            // What is on air stays there: an empty screen would be worse than the old picture.
            const bool known = library.item(r.id);
            post(QStringLiteral("“%1” was not found, so nothing changed on screen.").arg(r.name), true, known ? QStringLiteral("Locate…") : QString(), [this, id = r.id] { locate(id); });
            catalog.refresh({r});
            return true;
        }
        r.path = *path;
        if (r.kind == MediaItem::Kind::Audio) {
            // A track of a DJ playlist keeps the rules of its playlist, wherever it was started.
            if (r.id == m.id) if (const auto *p = library.playlistOf(r.id); p && p->dj) return dj.start(p->id, r.id);
            live->setAudio(LiveMedia{r});
            follow();
            return true;
        }
        // A slide of the announcements brings its picture to their layer.
        const bool announces = context->commands()->isAnnouncing();
        const auto layer = announces ? OutputLayer::Announcements : OutputLayer::Media;
        const auto now = onAir(layer);
        if (const auto &p = place(layer); !restart && !r.isForeground && now && files::same(now->item.path, r.path) && p && p->isPlaying()) {
            // Every slide of a song may carry the same background. It keeps running.
            if (now->item != r) putOnAir(LiveMedia{r, now->stamp}, layer);
            return true;
        }
        // The same background was only waiting for a video to end: it goes on where it was.
        if (!restart && !r.isForeground && !leavesAtEnd(r)) if (auto b = before.find(layer); b != before.end() && b->playback && files::same(b->media.item.path, r.path)) {
            b->media.item = r;
            if (goBack(layer)) return true;
        }
        putOnAir(LiveMedia{r}, layer);
        // The web page lies above it and would hide it.
        if (!announces && live->videoInput() == std::optional(browserID)) live->setVideoInput(std::nullopt);
        // Something shown for its own sake replaces the words.
        if (r.isForeground) { if (announces) live->setAnnouncement(std::nullopt); else live->setSlide(std::nullopt); }
        return true;
    }
    case Command::Kind::VideoInput: {
        if (c.id == browserID) { browser->show(); return true; }
        const auto all = library.inputs();
        if (std::none_of(all.begin(), all.end(), [&](const auto &i) { return i.id == c.id; })) { post(QStringLiteral("This video input is no longer in the list.")); return true; }
        live->setVideoInput(c.id);
        return true;
    }
    case Command::Kind::Record:
        if (!c.on) recorder->stop(); else if (const auto wrong = recorder->start(settings.value().recording)) post(*wrong);
        return true;
    case Command::Kind::Playlist: return c.playlistCommand == Command::PlaylistCommand::Press ? dj.press(c.id) : dj.start(c.id);
    default: return false;
    }
}
void MediaEngine::shown(const QString &cue)
{
    // Which layer it went to is seen by who has it now.
    const auto look = [&](const std::optional<LiveSlide> &s, OutputLayer l) {
        if (!s || s->cueID != cue) return;
        auto *d = s->document.isEmpty() ? nullptr : context->documents()->document(s->document);
        if (!d) return;
        for (const auto &c : d->content().cues) if (c.id() == cue) { shownOn(s, l, c); return; }
    };
    look(context->live()->slide(), OutputLayer::Media);
    look(context->live()->announcement(), OutputLayer::Announcements);
}
/// A slide takes over from something that was shown for its own sake, unless the slide brought it.
void MediaEngine::shownOn(const std::optional<LiveSlide> &, OutputLayer layer, const ProCue &cue)
{
    for (const auto &a : cue.actions()) if (a.media() && a.isEnabled()) return;
    auto *live = context->live();
    if (layer == OutputLayer::Media && live->videoInput() == std::optional(browserID)) live->setVideoInput(std::nullopt);
    if (const auto b = before.constFind(layer); b != before.constEnd() && b->media.item.isForeground) forget(layer);
    if (const auto m = onAir(layer); m && m->item.isForeground && !goBack(layer)) putOnAir(std::nullopt, layer);
}

// MARK: Following what is on air

double MediaEngine::pictureFade() const { const auto &t = context->live()->mediaTransition(); return t.kind == Transition::Kind::Cut ? 0 : std::max(0.0, t.duration); }
void MediaEngine::follow()
{
    if (isOver) return;
    // What is seen is noted first: starting one thing may change another, and that comes back here.
    const auto *live = context->live();
    if (seenPicture != live->media()) { seenPicture = live->media(); pictureChanged(seenPicture, OutputLayer::Media); }
    if (seenAnnounced != live->announcementMedia()) { seenAnnounced = live->announcementMedia(); pictureChanged(seenAnnounced, OutputLayer::Announcements); }
    if (seenSound != live->audio()) { seenSound = live->audio(); soundChanged(seenSound); }
    if (seenInput != live->videoInput()) { seenInput = live->videoInput(); inputChanged(seenInput); }
}
void MediaEngine::pictureChanged(const std::optional<LiveMedia> &next, OutputLayer layer)
{
    const auto old = place(layer);
    const double d = pictureFade();
    if (next && old && next->stamp == old->stamp) { old->update(next->item); publish(); return; }
    std::optional<Before> back;
    if (const auto b = before.constFind(layer); next && b != before.constEnd() && b->media.stamp == next->stamp) back = *b;
    if (back) { before.remove(layer); if (old) retire(old, old->item().settings().fadeOut.value_or(d), d); }
    else replace(old, next, layer, d);
    if (!next) { place(layer).reset(); publish(); return; }
    const double in = next->item.settings().fadeIn.value_or(d);
    if (back && back->playback) {
        const auto p = back->playback;
        place(layer) = p;
        p->update(next->item);
        p->fade({}, 1, in);
        if (back->plays && p->phase() != Phase::Ended) p->play();
        wake(); publish();
        return;
    }
    const auto p = make(*next, settings.value().masterVolume);
    p->lead = [this] { return pictureFade(); };
    p->isAnnounced = layer == OutputLayer::Announcements;
    // A cut must not go through black while the new picture is being read.
    if (d < 0.2) for (auto i = leaving.crbegin(); i != leaving.crend(); ++i) if ((*i)->isAnnounced == p->isAnnounced && (*i)->feed->hasPicture()) { p->feed->hold((*i)->feed); break; }
    if (back) { p->seek(back->position); if (!back->plays) p->pause(); }
    place(layer) = p;
    begin(p, in);
}
/// Something else comes onto a layer: keeps what has to come back and lets the rest go.
void MediaEngine::replace(const Player &old, const std::optional<LiveMedia> &next, OutputLayer layer, double d)
{
    const auto go = [&](const Player &p) { retire(p, p->item().settings().fadeOut.value_or(d), d); };
    if (!old || !next) { if (old) go(old); forget(layer); return; }
    const bool passes = movesOn || leavesAtEnd(old->item()) || old->item().id == next->item.id || old->phase() == Phase::Failed;
    // Nobody wants to come back to something that was itself only passing through, so what was there earlier stays the one.
    if (passes) go(old);
    else { forget(layer); before.insert(layer, Before{LiveMedia{old->item(), old->stamp}, old, old->position(), old->isPlaying()}); }
    const auto b = before.find(layer);
    if (b == before.end() || !b->playback) return;
    const auto kept = b->playback;
    if (leavesAtEnd(next->item)) {
        if (kept != old) return;
        const double fade = kept->item().settings().fadeOut.value_or(d);
        kept->fade({}, 0, fade);
        // It runs on under the transition and then waits.
        QTimer::singleShot(int((std::max(d, fade) + 0.15) * 1000), this, [this, layer, weak = std::weak_ptr(kept)] { const auto k = weak.lock(); if (k && before.value(layer).playback == k) k->pause(); });
    } else {
        // Its place is enough: the new item stays, unless somebody decides otherwise while it runs.
        b->position = kept->position(); b->playback.reset();
        if (kept == old) go(kept); else drop(kept);
    }
}
void MediaEngine::forget(OutputLayer layer) { if (const auto b = before.take(layer); b.playback) drop(b.playback); }
/// Ends what is on a layer and lets the picture or video from before go on. False when there is none.
bool MediaEngine::goBack(OutputLayer layer)
{
    const auto b = before.constFind(layer);
    if (b == before.constEnd()) return false;
    if (b->playback ? b->playback->phase() == Phase::Failed : !catalog.path(b->media.item)) return false;
    LiveMedia m = b->media;
    if (const auto *k = library.item(m.item.id)) { MediaItem i = *k; i.path = m.item.path; i.isForeground = m.item.isForeground; m.item = i; }
    putOnAir(m, layer);
    return true;
}
void MediaEngine::soundChanged(const std::optional<LiveMedia> &next)
{
    if (next && sound_ && next->stamp == sound_->stamp) { sound_->update(next->item); publish(); return; }
    const auto s = settings.value();
    const auto old = sound_;
    const bool crossing = old && old->phase() != Phase::Ended && next;
    const auto plan = dj.plan(next);
    // Music that comes back later only falls silent and waits where it is.
    if (old && plan && plan->holds) {
        old->fade({}, 0, plan->fadeOut);
        QTimer::singleShot(int(std::max(0.0, plan->fadeOut) * 1000) + 30, this, [weak = std::weak_ptr(old), n = old->fades()] { if (const auto p = weak.lock(); p && p->fades() == n) p->pause(); });
    } else if (old) retire(old, old->item().settings().fadeOut.value_or(plan ? plan->fadeOut : next ? s.crossfade : s.fadeOut), 0);
    if (!next) { sound_.reset(); publish(); return; }
    if (plan && plan->returning) {
        const auto back = plan->returning;
        sound_ = back;
        followQueue();
        back->update(next->item);
        back->fade({}, 1, plan->fadeIn);
        if (plan->plays) back->play();
        wake(); publish();
        return;
    }
    const auto p = make(*next, s.masterVolume);
    p->lead = [this] { return settings.value().crossfade; };
    if (plan) dj.prepare(*p, *plan);
    sound_ = p;
    followQueue();
    begin(p, next->item.settings().fadeIn.value_or(plan ? plan->fadeIn : crossing ? s.crossfade : s.fadeIn));
}
void MediaEngine::drop(const Player &p) { retire(p, p->isPlaying() ? 0.3 : 0, 0); }
MediaEngine::Player MediaEngine::make(const LiveMedia &m, double volume)
{
    auto p = std::make_shared<MediaPlayback>(m, &mixer);
    p->setMaster(volume); p->setDevice(outputDevice());
    p->onChange = [this, q = p.get()] { changed(q); };
    p->onEnd = [this, q = p.get()](bool early) { return ended(q, early); };
    p->onMarker = [this](const MediaMarker &x) { if (x.command) context->commands()->run(*x.command); };
    return p;
}
void MediaEngine::begin(const Player &p, double fadeIn)
{
    p->fade(fadeIn > 0.01 ? 0 : 1, 1, fadeIn);
    wake();
    p->load(catalog.path(p->item()));
    publish();
}
/// Lets the old item run on under the transition, then releases it.
void MediaEngine::retire(const Player &p, double d, double visible)
{
    p->onEnd = [](bool) { return false; }; p->onMarker = {};
    leaving.append(p);
    p->fade({}, 0, d);
    QTimer::singleShot(int((std::max(d, visible) + 0.15) * 1000), this, [this, p] { p->stop(); leaving.removeOne(p); });
}
void MediaEngine::changed(MediaPlayback *p)
{
    if (isOver) return;
    const bool isMine = p == picture_.get() || p == sound_.get() || p == announced_.get();
    if (p->phase() == Phase::Failed && isMine) {
        const auto i = p->item();
        post(QStringLiteral("“%1” cannot be played. %2").arg(i.name, p->problem()), true, library.item(i.id) ? QStringLiteral("Locate…") : QString(), [this, id = i.id] { locate(id); });
        catalog.refresh({i});
    }
    if (p == sound_.get()) dj.changedPhase(*p);
    wake(); publish();
}
bool MediaEngine::ended(MediaPlayback *p, bool early)
{
    const bool isPicture = p == picture_.get(), isSound = p == sound_.get(), isAnnounced = p == announced_.get();
    if (!isPicture && !isSound && !isAnnounced) return false;
    if (isSound && playQueued()) return true;
    if (isSound && !dj.current().isNull()) return dj.ended(*p, early);
    const MediaItem item = p->item();
    if (item.playback == PlaybackMode::Next) {
        if (const auto n = library.next(item.id); n && (n->id != item.id || !early)) {
            const bool was = std::exchange(movesOn, true);
            if (isAnnounced) context->commands()->announce([&] { play(*n); }); else play(*n);
            movesOn = was;
            return true;
        }
    }
    if (early) return false;
    // Changing what is on air while the player reports its end would come too early for it.
    if (isSound) QMetaObject::invokeMethod(this, [this, p] { if (sound_.get() == p) context->live()->setAudio(std::nullopt); }, Qt::QueuedConnection);
    else if (item.settings().clearsAtEnd) QMetaObject::invokeMethod(this, [this, p] {
        for (const auto l : {OutputLayer::Media, OutputLayer::Announcements}) if (place(l).get() == p) { if (!goBack(l)) putOnAir(std::nullopt, l); return; }
    }, Qt::QueuedConnection);
    return false;
}
/// Edits in the bin reach what is on air at once.
void MediaEngine::binChanged()
{
    auto *live = context->live();
    const auto fresh = [this](const std::optional<LiveMedia> &m) -> std::optional<LiveMedia> {
        const auto *i = m ? library.item(m->item.id) : nullptr;
        if (!i) return std::nullopt;
        LiveMedia r{*i, m->stamp};
        r.item.path = m->item.path; r.item.isForeground = m->item.isForeground;
        return r.item == m->item ? std::nullopt : std::optional(r);
    };
    if (const auto m = fresh(live->media())) live->setMedia(m);
    if (const auto m = fresh(live->announcementMedia())) live->setAnnouncementMedia(m);
    if (const auto m = fresh(live->audio())) live->setAudio(m);
    dj.listsChanged();
    if (!queue.isEmpty()) { auto q = queue; q.removeIf([this](const QUuid &i) { return !library.item(i); }); setQueue(q); }
    if (!sessions.isEmpty()) for (const auto &i : library.inputs()) if (const auto s = sessions.value(i.id)) s->update(i);
    wants.start();
    publish();
}

// MARK: Pictures for outputs

QQuickItem *MediaEngine::makeItem(const LiveMedia &media, QQuickItem *parent)
{
    follow();
    QList<Player> all{picture_, announced_};
    all += leaving;
    for (const auto &p : std::as_const(all)) if (p && p->stamp == media.stamp) return SurfaceItem::make(p->feed, parent);
    return nullptr;
}
QQuickItem *MediaEngine::makeInputItem(const QUuid &input, QQuickItem *parent)
{
    follow();
    const auto s = sessions.value(input);
    return s ? SurfaceItem::make(s->feed, parent) : nullptr;
}

// MARK: Video inputs

void MediaEngine::inputChanged(const std::optional<QUuid> &id)
{
    if (id == liveInput) return;
    if (liveInput) release(*liveInput, pictureFade() + 0.15);
    liveInput = id;
    if (id) if (const auto s = hold(*id)) s->setLevel(settings.value().masterVolume);
}
std::shared_ptr<InputSession> MediaEngine::hold(const QUuid &id)
{
    std::optional<MediaItem> item;
    if (id == browserID) item = browserItem();
    else for (const auto &i : library.inputs()) if (i.id == id) { item = i; break; }
    if (!item) return nullptr;
    ++users[id];
    if (const auto s = sessions.value(id)) return s;
    auto s = std::make_shared<InputSession>(*item, &mixer);
    s->setDevice(outputDevice()); s->setLevel(0);
    sessions.insert(id, s);
    connect(s.get(), &InputSession::phaseChanged, this, [this, id, q = s.get()] {
        emit sessionsChanged();
        if (q->phase() != InputSession::Phase::Failed) return;
        post(q->problem());
        // Take a dead input off the air so the layers below show again.
        QMetaObject::invokeMethod(this, [this, id] { if (context->live()->videoInput() == std::optional(id)) context->live()->setVideoInput(std::nullopt); }, Qt::QueuedConnection);
    });
    // The caller gets it first, then it may fail.
    QMetaObject::invokeMethod(s.get(), [w = std::weak_ptr(s)] { if (const auto s = w.lock()) s->start(); }, Qt::QueuedConnection);
    emit sessionsChanged();
    return s;
}
void MediaEngine::release(const QUuid &id, double after)
{
    QTimer::singleShot(int(after * 1000), this, [this, id] {
        const auto n = users.find(id);
        if (n == users.end()) return;
        if (*n > 1) { --*n; if (liveInput != std::optional(id)) if (const auto s = sessions.value(id)) s->setLevel(0); return; }
        users.erase(n);
        if (const auto s = sessions.take(id)) s->stop();
        emit sessionsChanged();
    });
}

// MARK: Previews

std::shared_ptr<MediaPlayback> MediaEngine::preview(const MediaItem &i)
{
    auto p = std::make_shared<MediaPlayback>(LiveMedia{i}, nullptr, false);
    previews.append(p);
    p->load(catalog.path(i));
    wake();
    return p;
}
void MediaEngine::endPreview(const std::shared_ptr<MediaPlayback> &p) { if (!p) return; p->stop(); previews.removeOne(p); }

// MARK: Transport

const MediaEngine::Player &MediaEngine::playing(OutputLayer l) const
{
    static const Player none;
    return l == OutputLayer::Media ? picture_ : l == OutputLayer::Audio ? sound_ : l == OutputLayer::Announcements ? announced_ : none;
}
std::optional<PlaybackStatus> MediaEngine::playback(OutputLayer layer) const
{
    if (layer == OutputLayer::VideoInput && web.isShown() && web.hasLength()) return PlaybackStatus{web.position(), web.length(), web.isPlaying()};
    const auto &p = playing(layer);
    if (!p || p->isStill() || p->phase() == Phase::Failed) return std::nullopt;
    return PlaybackStatus{p->position(), p->duration(), p->isPlaying()};
}
bool MediaEngine::perform(const PlaybackAction &a, OutputLayer layer)
{
    if (layer == OutputLayer::VideoInput) return browser->perform(a);
    const auto p = playing(layer);
    if (!p || p->phase() == Phase::Failed) return false;
    switch (a.kind) {
    case PlaybackAction::Kind::Play: p->play(); break;
    case PlaybackAction::Kind::Pause: p->pause(); break;
    case PlaybackAction::Kind::Toggle: if (p->isPlaying()) p->pause(); else p->play(); break;
    case PlaybackAction::Kind::Seek: if (p->isStill() || !std::isfinite(a.seconds)) return false; p->seek(a.seconds); break;
    case PlaybackAction::Kind::Skip: if (p->isStill() || !std::isfinite(a.seconds)) return false; p->seek(std::max(p->inPoint(), std::min(p->position() + a.seconds, p->outPoint() - 0.05))); break;
    }
    wake(); publish();
    return true;
}
void MediaEngine::jumpToLast(double seconds, OutputLayer layer)
{
    if (layer == OutputLayer::VideoInput) { if (web.hasLength()) browser->perform({PlaybackAction::Kind::Seek, web.length() - seconds}); return; }
    if (const auto p = playing(layer); p && p->duration()) { p->seek(std::max(p->inPoint(), p->outPoint() - seconds)); publish(); }
}
void MediaEngine::jumpToNextMarker(OutputLayer layer)
{
    const auto p = playing(layer);
    if (!p) return;
    std::optional<double> t;
    for (const auto &m : p->item().settings().markers) if (m.time > p->position() + 0.05 && (!t || m.time < *t)) t = m.time;
    if (t) { p->seek(*t); publish(); }
}
void MediaEngine::step(int d, OutputLayer layer)
{
    const auto p = playing(layer);
    if (!p) return;
    // Like on any player: back first returns to the start of the track.
    if (d < 0 && p->position() - p->inPoint() > 3) { p->seek(p->inPoint()); publish(); return; }
    if (d > 0 && layer == OutputLayer::Audio && playQueued()) return;
    if (layer == OutputLayer::Audio && !dj.current().isNull()) { dj.step(d); return; }
    if (const auto n = library.next(p->item().id, d)) { if (p == announced_) context->commands()->announce([&] { play(*n); }); else play(*n); }
}

// MARK: After this track

void MediaEngine::setQueue(const QList<QUuid> &q) { if (q == queue) return; queue = q; followQueue(); emit queueChanged(); }
void MediaEngine::followQueue() { if (sound_) sound_->setFollows(!dj.current().isNull() || !queue.isEmpty() ? std::optional(PlaybackMode::Next) : std::nullopt); }
void MediaEngine::playAfter(const QSet<QUuid> &ids)
{
    auto q = queue;
    for (const auto &i : library.everything()) if (ids.contains(i.id) && i.kind == MediaItem::Kind::Audio && !q.contains(i.id)) q.append(i.id);
    setQueue(q);
}
void MediaEngine::unqueue(const QSet<QUuid> &ids) { auto q = queue; q.removeIf([&](const QUuid &i) { return ids.contains(i); }); setQueue(q); }
bool MediaEngine::playQueued()
{
    const MediaItem *next = nullptr;
    for (const auto &id : std::as_const(queue)) if (const auto *i = library.item(id); i && !catalog.isMissing(*i)) { next = i; break; }
    if (!next) { setQueue({}); return false; }
    const MediaItem i = *next;
    const auto rest = queue.mid(queue.indexOf(i.id) + 1);
    // The old track leaves first, or it would begin its loop again while it fades away.
    play(i);
    setQueue(rest);
    return true;
}

// MARK: Clock

QList<MediaEngine::Player> MediaEngine::waiting() const
{
    QList<Player> r;
    if (dj.held()) r.append(dj.held()->playback);
    for (const auto &b : before) if (b.playback) r.append(b.playback);
    return r;
}
QList<MediaEngine::Player> MediaEngine::audible() const { QList<Player> r; for (const auto &p : {picture_, sound_, announced_}) if (p) r.append(p); return r + waiting() + leaving; }
void MediaEngine::wake() { if (!clock.isActive() && !isOver) { clock.start(); exact = keepTimersExact("Media plays"); } }
void MediaEngine::tick()
{
    const double now = hostNow();
    // Copies: what ends may start something else and change the lists.
    const auto all = audible() + previews;
    bool busy = false;
    for (const auto &p : all) { p->tick(now); busy |= p->isBusy(); }
    if (now - lastPublish > 0.1) publish();
    if (!busy) { clock.stop(); exact.reset(); publish(); }
}
void MediaEngine::publish()
{
    if (isOver) return;
    lastPublish = hostNow();
    const auto set = [this](TransportLane &lane, const Player &p) {
        TransportLane::State s;
        if (p) {
            s.item = p->item(); s.phase = p->phase(); s.problem = p->phase() == Phase::Failed ? p->problem() : QString(); s.position = p->position();
            if (!p->isStill()) s.duration = p->duration();
            if (p->duration()) s.end = p->outPoint();
            if (leavesAtEnd(s.item.value()) && s.item->playback != PlaybackMode::Next) if (const auto b = before.constFind(lane.layer); b != before.constEnd()) s.back = b->media.item.name;
        }
        lane.set(s);
    };
    set(video, picture_); set(audio, sound_); set(announcements, announced_);
    // Outputs draw again whenever these change, so they are told only when the shown second does.
    const auto whole = [](std::optional<double> v) { return v ? std::optional(std::ceil(*v)) : v; };
    std::optional<double> v, a;
    // A looping background has no end worth counting down to.
    if (picture_) { const auto &i = picture_->item(); if (!(i.playback == PlaybackMode::Loop && !i.isForeground && !i.settings().loopCount)) v = picture_->phase() == Phase::Ended ? std::optional(0.0) : picture_->remaining(); }
    if (sound_) a = sound_->phase() == Phase::Ended ? std::optional(0.0) : sound_->remaining();
    context->live()->setVideoRemaining(whole(web.isShown() ? web.remaining() : v));
    context->live()->setAudioRemaining(whole(a));
}

// MARK: Sound settings

/// The chosen device while it is connected, otherwise the system's.
QByteArray MediaEngine::outputDevice() const { const auto d = settings.outputDevice(); return d && outputs.has(*d) ? d->toUtf8() : QByteArray(); }
void MediaEngine::applySettings()
{
    const auto &s = settings.value();
    for (const auto &p : {picture_, sound_, announced_}) if (p) p->setMaster(s.masterVolume);
    for (const auto &p : waiting()) p->setMaster(s.masterVolume);
    if (liveInput) if (const auto x = sessions.value(*liveInput)) x->setLevel(s.masterVolume);
    applyDevice();
    context->live()->setMediaTransition(s.transition);
}
void MediaEngine::applyDevice()
{
    const auto d = outputDevice();
    for (const auto &p : audible()) p->setDevice(d);
    for (const auto &s : std::as_const(sessions)) s->setDevice(d);
}
void MediaEngine::devicesChanged()
{
    if (const auto d = settings.outputDevice(); d && !outputs.has(*d)) {
        const auto all = audible();
        if (std::any_of(all.begin(), all.end(), [&](const Player &p) { return p->device() == d->toUtf8(); })) post(QStringLiteral("The chosen audio device was disconnected. Sound now goes to %1.").arg(outputs.defaultName()));
    }
    mixer.devicesChanged();
    applyDevice();
}

// MARK: Files

void MediaEngine::locate(const QUuid &id)
{
    const auto *i = library.item(id);
    if (!i) return;
    desktop::choose(mediafiles::choice(QStringLiteral("Choose the file for “%1”.").arg(i->name), QStringLiteral("Use this file"), {i->kind}), [self = QPointer(this), id](const QStringList &l) { if (self) self->library.relink(id, l.first()); });
}
void MediaEngine::locateAll()
{
    desktop::Choice c;
    c.title = QStringLiteral("Choose a folder to search for missing files. Folders inside it are searched too."); c.button = QStringLiteral("Search"); c.folder = true;
    desktop::choose(c, [self = QPointer(this)](const QStringList &l) {
        if (!self) return;
        const auto lost = self->library.missing().size();
        self->library.relinkMissing(l.first(), [self, lost](int n) { if (self) self->post(n == lost ? QStringLiteral("All %1 missing files were found.").arg(n) : QStringLiteral("Found %1 of %2 missing files.").arg(n).arg(lost), n == 0); });
    });
}
void MediaEngine::add(const QStringList &paths, const QUuid &playlist, const QUuid &before)
{
    library.add(paths, playlist, before, [self = QPointer(this)](const MediaLibrary::ImportResult &r) {
        if (!self) return;
        const auto some = [](const QStringList &l) { return l.mid(0, 3).join(QStringLiteral(", ")) + (l.size() > 3 ? QStringLiteral(" and %1 more").arg(l.size() - 3) : QString()) + u'.'; };
        QStringList t;
        if (!r.failed.isEmpty()) t.append(QStringLiteral("Could not copy ") + some(r.failed));
        if (!r.skipped.isEmpty()) t.append(QStringLiteral("Not a picture, video or sound: ") + some(r.skipped));
        if (r.elsewhere > 0) t.append(QStringLiteral("%1 %2 went to the other bin, where that kind belongs.").arg(r.elsewhere).arg(r.elsewhere == 1 ? QStringLiteral("file") : QStringLiteral("files")));
        if (!t.isEmpty()) self->post(t.join(u' '), !r.failed.isEmpty() || r.added.isEmpty());
    });
}
void MediaEngine::remove(const QSet<QUuid> &ids)
{
    QList<MediaItem> gone;
    for (const auto &i : library.everything()) if (ids.contains(i.id)) gone.append(i);
    if (gone.isEmpty()) return;
    library.remove(ids);
    const bool isInput = gone.size() == 1 && gone[0].kind == MediaItem::Kind::Input, sounds = std::all_of(gone.begin(), gone.end(), [](const auto &i) { return i.kind == MediaItem::Kind::Audio; });
    context->postUndoable(gone.size() == 1 ? QStringLiteral("Removed “%1”.").arg(gone[0].name) + (isInput ? QString() : QStringLiteral(" The file stays on disk."))
                                           : QStringLiteral("Removed %1 %2. The files stay on disk.").arg(QString::number(gone.size()), sounds ? QStringLiteral("tracks") : QStringLiteral("items")));
}
void MediaEngine::removePlaylist(const QUuid &id)
{
    const auto *p = library.playlist(id);
    if (!p) return;
    const QString name = p->name;
    library.removePlaylist(id);
    context->postUndoable(QStringLiteral("Deleted “%1”. The files stay on disk.").arg(name));
}

} // namespace amvon
