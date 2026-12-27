#include "Source.h"
#include <QUrl>
#include <cmath>

namespace amvon {

// MARK: From memory

void ClipSource::open(const QString &path)
{
    clip = SoundClip::open(path);
    voice = std::make_shared<Voice>(clip);
    voice->setGain(gain); voice->setDevice(device);
    connect(&watch, &QTimer::timeout, this, &ClipSource::look);
    watch.start(5);
}
void ClipSource::look()
{
    const auto s = clip->state();
    if (s == SoundClip::State::TooLong) { watch.stop(); emit tooLong(); return; }
    if (s == SoundClip::State::Failed) { watch.stop(); emit failed(); return; }
    // What a file says about its length may be missing, or a little wrong: once it is read, the length is exact.
    if (clip->length() > 0 && (!isKnown || s == SoundClip::State::Ready)) { isKnown = true; emit opened(double(clip->length()) / sound::rate); }
    if (isKnown && !isReady && (s == SoundClip::State::Ready || clip->ready() > voice->position() + sound::rate / 2)) { isReady = true; emit ready(); }
    if (s == SoundClip::State::Ready) watch.stop(); else watch.start(isReady ? 100 : 5);
}
void ClipSource::setPart(const Part &p)
{
    const auto f = [](double t) { return qint64(std::llrint(t * sound::rate)); };
    voice->setPart(f(p.in), f(p.out), p.times, f(p.overlap));
}
void ClipSource::seek(double t, bool anew) { voice->jump(qint64(std::llrint(t * sound::rate)), anew); }
void ClipSource::run(bool on)
{
    voice->run(on);
    if (on && !isAdded && mixer) { isAdded = true; mixer->add(voice); }
}

// MARK: While it is read

namespace {
std::atomic<int> reels = 0, decks = 0;
}
/// How the reel, on its thread, reaches the one who made it.
struct Link { std::mutex m; ReelSource *owner = nullptr; };

class ReelSource::Reel : public QObject {
public:
    /// One player with what it hands over. The players' own threads call `picture` and `heard`.
    struct Deck {
        Deck() { ++decks; }
        ~Deck() { --decks; }
        std::shared_ptr<SoundStream> stream = std::make_shared<SoundStream>();
        std::shared_ptr<Voice> voice = std::make_shared<Voice>(stream);
        SoundConverter converter;
        std::vector<float> shaped;
        QVideoSink sink;
        QAudioBufferOutput ears;
        int slot = 0;
        bool isLoaded = false, isPrimed = false, isRunning = false, hasPictures = false;
        /// Its pictures go to the outputs; nothing of it is wanted any more; its voice is in the mix; sound has come since the last jump.
        bool isLive = false, isDone = false, isAdded = false, soundBegan = false;
        /// The first picture waits here until it goes on air.
        QVideoFrame first;
        /// Place and moment of the last picture or piece of sound.
        double place = 0, moment = 0;
        /// The place that was asked for; what still comes from elsewhere is left out.
        std::optional<double> awaited;
        double askedAt = 0;
        /// The start of this round comes out of the end of the one before.
        bool comesSoftly = false;
        /// The players count sound on through their loops: what to take off, the next piece, when the last one came, and its round.
        double soundBase = 0, soundNext = 0, soundMoment = 0;
        int soundRound = 0;
        // The last member, so that it goes first and nothing calls into the rest any more.
        QMediaPlayer player;
    };

    Reel(std::shared_ptr<Link> l, std::shared_ptr<SurfaceFeed> f, Mixer *m, bool wantsVideo) : link(std::move(l)), feed(std::move(f)), mixer(m), wantsVideo(wantsVideo) {}

    // MARK: From the main thread
    double position()
    {
        std::lock_guard l(m);
        if (asked) return *asked;
        return now ? at(*now) : part.in;
    }
    void setGain(double g) { std::lock_guard l(m); gain = g; for (auto *d : {now.get(), spare.get()}) if (d) d->voice->setGain(g); }
    void setDevice(const QByteArray &id) { std::lock_guard l(m); device = id; for (auto *d : {now.get(), spare.get()}) if (d) d->voice->setDevice(id); }
    void fade(std::optional<double> from, double to, double seconds)
    {
        std::lock_guard l(m);
        fadeFrom = from ? *from : levelNow();
        fadeTo = to; fadeStart = hostNow(); fadeEnd = fadeStart + seconds;
        for (auto *d : {now.get(), spare.get()}) if (d) d->voice->fade(fadeFrom, to, seconds);
    }
    double level() { std::lock_guard l(m); return levelNow(); }
    std::atomic<int> turns = 0;
    std::atomic<bool> atEnd = false;
    /// The place that was asked for and is not reached yet.
    void ask(double t) { std::lock_guard l(m); asked = t; }

    // MARK: On its own thread
    void open(const QString &p)
    {
        path = p;
        next.setSingleShot(true); next.setTimerType(Qt::PreciseTimer);
        late.setSingleShot(true);
        connect(&next, &QTimer::timeout, this, [this] { plan(); });
        connect(&late, &QTimer::timeout, this, [this] { if (now) settle(*now); });
        auto d = make();
        d->isLive = true;
        auto &player = d->player;
        { std::lock_guard l(m); now = std::move(d); }
        player.setSource(QUrl::fromLocalFile(path));
    }
    void setPart(const Part &p)
    {
        const Part old = part;
        { std::lock_guard l(m); part = p; }
        if (!isKnown) return;
        // A loop with a seam of its own is played by two in turn.
        const bool pair = part.times != std::optional(1) && (!isWhole() || part.overlap > 0);
        const int loops = !pair && isWhole() ? (p.times ? std::max(1, *p.times) : int(QMediaPlayer::Infinite)) : 1;
        if (now->player.loops() != loops) now->player.setLoops(loops);
        if (pair && !spare) {
            auto d = make();
            auto &player = d->player;
            { std::lock_guard l(m); spare = std::move(d); }
            player.setSource(QUrl::fromLocalFile(path));
        } else if (!pair && spare) {
            if (spare->isRunning) swap();
            std::unique_ptr<Deck> gone;
            { std::lock_guard l(m); gone = std::move(spare); }
            gone->voice->finish();
        } else if (spare && old.in != p.in && !spare->isRunning && spare->isLoaded) prime(*spare, p.in);
        const bool soft = pair && p.overlap > 0;
        QMetaObject::invokeMethod(feed.get(), [f = feed, soft] { f->setDouble(soft); }, Qt::QueuedConnection);
        plan();
    }
    void seek(double t, bool anew)
    {
        if (anew) { std::lock_guard l(m); rounds = 0; turns = 0; }
        if (!isKnown) return;
        // While somebody drags, only the newest place matters.
        if (isMoving && !anew) { wanted = t; return; }
        go(t);
    }
    void run(bool on)
    {
        runs = on;
        if (!isKnown) return;
        if (on) {
            atEnd = false;
            { std::lock_guard l(m); now->isRunning = true; now->isDone = false; now->moment = hostNow(); }
            now->voice->run(true);
            now->player.play();
            plan();
            return;
        }
        next.stop();
        // In the middle of a dissolve the new round is the one that counts.
        if (spare && spare->isRunning) swap();
        { std::lock_guard l(m); now->place = at(*now); now->moment = hostNow(); now->isRunning = false; }
        now->player.pause();
        now->voice->run(false);
    }
    void close()
    {
        next.stop(); late.stop();
        std::unique_ptr<Deck> a, b;
        { std::lock_guard l(m); a = std::move(now); b = std::move(spare); for (auto *d : {a.get(), b.get()}) if (d) { d->isLive = false; d->isDone = true; } }
        for (auto *d : {a.get(), b.get()}) if (d) d->voice->finish();
    }

private:
    template<class F> void say(F f)
    {
        std::lock_guard l(link->m);
        if (link->owner) QMetaObject::invokeMethod(link->owner, [o = link->owner, f] { f(o); }, Qt::QueuedConnection);
    }
    std::unique_ptr<Deck> make()
    {
        auto d = std::make_unique<Deck>();
        Deck *p = d.get();
        {
            std::lock_guard l(m);
            p->voice->setGain(gain); p->voice->setDevice(device);
            const double left = fadeEnd - hostNow();
            // It joins a fade that is on its way.
            p->voice->fade(left > 0 ? levelNow() : fadeTo, fadeTo, std::max(0.0, left));
        }
        connect(&p->sink, &QVideoSink::videoFrameChanged, &p->sink, [this, p](const QVideoFrame &f) { picture(*p, f); }, Qt::DirectConnection);
        connect(&p->ears, &QAudioBufferOutput::audioBufferReceived, &p->ears, [this, p](const QAudioBuffer &b) { heard(*p, b); }, Qt::DirectConnection);
        connect(&p->player, &QMediaPlayer::mediaStatusChanged, this, [this, p](QMediaPlayer::MediaStatus s) { changed(*p, s); });
        connect(&p->player, &QMediaPlayer::errorOccurred, this, [this, p] { if (p == now.get() && !isKnown) fail(); });
        if (wantsVideo) p->player.setVideoSink(&p->sink);
        p->player.setAudioBufferOutput(&p->ears);
        return d;
    }
    void fail() { say([](ReelSource *o) { emit o->failed(); }); }
    bool isCurrent(const Deck &d) const { return &d == now.get(); }
    bool isWhole() const { return part.in < 0.02 && part.out > duration - 0.03; }
    bool hasNext() const { return !part.times || rounds + 1 < *part.times; }
    /// Where a player is now. Under the lock.
    double at(const Deck &d) const
    {
        if (d.awaited) return *d.awaited;
        if (!d.isRunning) return d.place;
        // One that has shown nothing for so long is stuck, not further on.
        double t = d.place + std::min(hostNow() - d.moment, 3.0);
        if (t >= duration && isWhole() && hasNext() && part.overlap <= 0) t -= duration;
        return std::clamp(t, 0.0, std::max(part.out, d.place));
    }
    void changed(Deck &d, QMediaPlayer::MediaStatus s)
    {
        if (s == QMediaPlayer::LoadedMedia && !d.isLoaded) {
            { std::lock_guard l(m); d.isLoaded = true; d.hasPictures = wantsVideo && d.player.hasVideo(); }
            if (!isCurrent(d)) { prime(d, part.in); return; }
            const double length = double(d.player.duration()) / 1000;
            if (length <= 0 || (!d.player.hasVideo() && !d.player.hasAudio())) { fail(); return; }
            isKnown = true;
            { std::lock_guard l(m); duration = length; if (part.out <= 0) part.out = length; }
            // The answer tells which part plays, and where to go.
            say([length](ReelSource *o) { emit o->opened(length); });
        } else if (s == QMediaPlayer::EndOfMedia && isCurrent(d) && !isMoving) {
            if (spare && (spare->isRunning || hasNext())) return;
            // The player counts its loops through jumps, and may think that it is through.
            if (isWhole() && hasNext() && runs) { { std::lock_guard l(m); ++rounds; turns = rounds; } prime(d, part.in); return; }
            finish();
        } else if (s == QMediaPlayer::InvalidMedia && isCurrent(d) && !isKnown) fail();
    }
    /// Brings a player to a place, where it waits, or goes on from there if the reel runs.
    void prime(Deck &d, double t)
    {
        const bool current = isCurrent(d);
        {
            std::lock_guard l(m);
            d.awaited = t; d.askedAt = hostNow(); d.isPrimed = d.isDone = d.soundBegan = false;
            d.first = {}; d.place = t; d.moment = d.askedAt; d.soundRound = rounds;
            d.isRunning = current && runs;
            d.stream->restart(t);
        }
        d.player.setPosition(qint64(std::llround(t * 1000)));
        if (current && runs) { d.voice->run(true); d.player.play(); } else d.player.pause();
        // Files whose pictures end before their sound never show one for the last seconds.
        if (!d.hasPictures) settle(d);
        else if (current) late.start(1500);
        else QTimer::singleShot(1500, this, [this, p = &d, asked = d.askedAt] { if (p == spare.get() && p->askedAt == asked) settle(*p); });
    }
    /// It has arrived, or will not any more.
    void settle(Deck &d)
    {
        {
            std::lock_guard l(m);
            if (d.isPrimed) return;
            d.isPrimed = true;
            if (d.awaited && hostNow() - d.askedAt > 1.4) d.awaited.reset();
        }
        if (!isCurrent(d)) { plan(); return; }
        late.stop();
        isMoving = false;
        if (wanted) { const double t = *wanted; wanted.reset(); go(t); return; }
        { std::lock_guard l(m); asked.reset(); }
        say([](ReelSource *o) { emit o->ready(); });
        plan();
    }
    void go(double t)
    {
        isMoving = true; atEnd = false;
        if (spare && spare->isRunning) { rest(*spare); prime(*spare, part.in); }
        { std::lock_guard l(m); now->isLive = true; now->comesSoftly = false; }
        QMetaObject::invokeMethod(feed.get(), [f = feed, s = now->slot] { f->setTop(s, 0); }, Qt::QueuedConnection);
        prime(*now, t);
    }
    void rest(Deck &d) { { std::lock_guard l(m); d.isLive = d.isRunning = false; } d.player.pause(); }
    /// The one that waited or comes in takes over; the other goes back to the start.
    void swap()
    {
        rest(*now);
        { std::lock_guard l(m); std::swap(now, spare); }
        // What the old one has handed over is still on its way to the ear.
        QTimer::singleShot(80, this, [this, d = spare.get()] { if (spare.get() == d && !d->isRunning) { d->voice->run(false); prime(*d, part.in); } });
    }
    /// Looks what comes next, and waits for it.
    void plan()
    {
        next.stop();
        if (!runs || !isKnown || atEnd || isMoving) return;
        const auto wait = [this](double s) { next.start(std::clamp(int(s * 1000), 1, 500)); };
        double t;
        { std::lock_guard l(m); t = at(*now); }
        const double left = part.out - t;
        if (spare && spare->isRunning) {
            if (left > 0.001) wait(left); else { swap(); plan(); }
            return;
        }
        if (!spare || !hasNext()) {
            // At the end of the file the player says so itself.
            if (part.out > duration - 0.03 && (isWhole() || left > -0.5)) { if (!isWhole()) wait(std::max(left, 0.1)); return; }
            if (left > 0.001) wait(left); else finish();
            return;
        }
        const double due = left - part.overlap;
        if (due > 0.0015) { wait(due); return; }
        if (!spare->isPrimed) { next.start(2); return; }
        begin();
    }
    /// The next round, by the one that waited at the start.
    void begin()
    {
        const bool soft = part.overlap > 0;
        QVideoFrame f;
        int slot;
        {
            std::lock_guard l(m);
            turns = ++rounds;
            Deck &d = *spare;
            slot = d.slot = soft ? 1 - now->slot : now->slot;
            d.isLive = d.isRunning = true; d.place = part.in; d.moment = hostNow(); d.comesSoftly = soft; d.soundRound = rounds;
            f = std::exchange(d.first, {});
            if (!soft) { now->isLive = false; now->isDone = true; }
        }
        spare->voice->run(true);
        spare->player.play();
        if (f.isValid()) feed->push(slot, f);
        if (soft) QMetaObject::invokeMethod(feed.get(), [fd = feed, slot, s = part.overlap] { fd->setTop(slot, s); }, Qt::QueuedConnection);
        else swap();
        plan();
    }
    void finish()
    {
        if (atEnd) return;
        next.stop();
        { std::lock_guard l(m); now->isRunning = false; now->isDone = true; now->place = part.out; now->awaited.reset(); asked.reset(); }
        atEnd = true;
        now->player.pause();
        QTimer::singleShot(60, this, [this] { if (atEnd && now) now->voice->run(false); });
    }

    // MARK: On the threads of the players
    void picture(Deck &d, const QVideoFrame &f)
    {
        // An empty one says that the file is over; the last picture stays.
        if (!f.isValid()) return;
        const double t = std::max(0.0, double(f.startTime()) / 1e6), e = std::max(t, double(f.endTime()) / 1e6), h = hostNow();
        bool arrives = false, live = false, over = false;
        int slot = 0;
        {
            std::lock_guard l(m);
            if (d.isDone) return;
            if (d.awaited) {
                if ((t > *d.awaited + 0.1 || e < *d.awaited - 0.1) && h - d.askedAt < 1.2) return;
                arrives = true;
            } else if (d.isPrimed && t < d.place - std::min(0.2, duration / 3) && isWhole()) {
                // The player has begun the file again.
                if (hasNext()) {
                    turns = ++rounds;
                    d.soundBase = d.soundNext - (t + h - d.soundMoment); d.soundRound = rounds;
                } else d.isDone = over = true;
            }
            if (!over) {
                if (!arrives && part.out < duration - 0.02 && t >= part.out - 0.002) return;
                d.place = arrives ? std::max(t, *d.awaited) : t; d.moment = h; d.awaited.reset();
                live = d.isLive; slot = d.slot;
                if (!live) d.first = f;
            }
        }
        if (over) { QMetaObject::invokeMethod(this, [this] { if (now) finish(); }, Qt::QueuedConnection); return; }
        if (live) {
            if (!isMeasured.exchange(true)) {
                QSizeF s = f.surfaceFormat().viewport().size();
                const auto r = f.rotation();
                if ((f.surfaceFormat().rotation() == QtVideo::Rotation::Clockwise90 || f.surfaceFormat().rotation() == QtVideo::Rotation::Clockwise270) != (r == QtVideo::Rotation::Clockwise90 || r == QtVideo::Rotation::Clockwise270)) s.transpose();
                QMetaObject::invokeMethod(feed.get(), [fd = feed, s] { fd->setSize(s); }, Qt::QueuedConnection);
            }
            feed->push(slot, f);
        }
        if (arrives) QMetaObject::invokeMethod(this, [this, p = &d] { if (p == now.get() || p == spare.get()) settle(*p); }, Qt::QueuedConnection);
    }
    void heard(Deck &d, const QAudioBuffer &b)
    {
        if (!b.isValid() || b.frameCount() <= 0) return;
        const double absolute = double(b.startTime()) / 1e6, length = double(b.duration()) / 1e6, h = hostNow();
        double t, cut = 1e18, in, lap, outAt = 1e18;
        bool soft, isFirst = false;
        {
            std::lock_guard l(m);
            if (d.isDone || !d.isRunning) return;
            if (!d.soundBegan) {
                const double wanted = d.awaited ? *d.awaited : d.place;
                // After a jump the players begin to count anew, or go on from the loops before.
                if (std::abs(absolute - wanted) < 0.5) d.soundBase = 0;
                else if (std::abs(absolute - d.soundBase - wanted) >= 0.5) { if (h - d.askedAt < 0.3) return; d.soundBase = absolute - wanted; }
                d.soundBegan = true; d.converter.reset();
            } else if (std::abs(absolute - d.soundNext) > 0.25) d.soundBase += absolute - d.soundNext;
            d.soundNext = absolute + length; d.soundMoment = h;
            t = absolute - d.soundBase;
            if (isWhole() && t >= duration - 0.0005) {
                d.soundBase += duration; t -= duration; ++d.soundRound;
                if (!d.hasPictures && hasNext()) turns = rounds = d.soundRound;
            }
            if (part.times && d.soundRound >= *part.times) return;
            if (!d.hasPictures || h - d.moment > 0.5) { d.place = t; d.moment = h; d.awaited.reset(); }
            if (part.out < duration - 0.02) cut = part.out;
            in = part.in; lap = part.overlap; soft = d.comesSoftly;
            if (lap > 0 && !(part.times && d.soundRound + 1 >= *part.times)) outAt = part.out - lap;
            if (!d.isAdded && mixer) d.isAdded = isFirst = true;
        }
        if (isFirst) mixer->add(d.voice);
        auto s = d.converter.convert(b);
        int n = int(s.size() / 2);
        if (t + double(n) / sound::rate > cut) n = int((cut - t) * sound::rate);
        if (n <= 0) return;
        if ((soft && t < in + lap) || t + double(n) / sound::rate > outAt) {
            d.shaped.assign(s.begin(), s.begin() + n * 2);
            for (int i = 0; i < n; ++i) {
                const double x = t + double(i) / sound::rate;
                double g = soft && x < in + lap ? sound::loudness((x - in) / lap) : 1;
                if (x > outAt) g *= sound::loudness(1 - (x - outAt) / lap);
                d.shaped[size_t(i) * 2] *= float(g); d.shaped[size_t(i) * 2 + 1] *= float(g);
            }
            s = d.shaped;
        }
        d.stream->push(s.data(), n, t);
    }

    /// The mixer knows it once there is sound; a video without any goes by the clock.
    double levelNow() const
    {
        if (now && now->isAdded) return now->voice->level();
        const double t = hostNow();
        return t >= fadeEnd ? fadeTo : fadeFrom + (fadeTo - fadeFrom) * (t - fadeStart) / (fadeEnd - fadeStart);
    }

    std::shared_ptr<Link> link;
    std::shared_ptr<SurfaceFeed> feed;
    Mixer *mixer;
    const bool wantsVideo;
    QString path;
    QTimer next{this}, late{this};
    /// Everything below, and what the decks know, is seen by several threads. The reel's own thread is the only one that changes `now`, `spare`, `part` and `duration`, so it may read those without the lock.
    std::mutex m;
    std::unique_ptr<Deck> now, spare;
    Part part;
    double duration = 0, gain = 1, fadeFrom = 1, fadeTo = 1, fadeStart = 0, fadeEnd = 0;
    QByteArray device;
    std::optional<double> asked;
    int rounds = 0;
    std::atomic<bool> isMeasured = false;
    bool isKnown = false, runs = false, isMoving = false;
    std::optional<double> wanted;
};

ReelSource::ReelSource(std::shared_ptr<SurfaceFeed> f, Mixer *m, bool wantsVideo) : link(std::make_shared<Link>())
{
    link->owner = this;
    thread = new QThread;
    thread->setObjectName(QStringLiteral("Amvon plays"));
    reel = new Reel(link, std::move(f), m, wantsVideo);
    reel->moveToThread(thread);
    connect(thread, &QThread::finished, reel, &QObject::deleteLater);
    connect(thread, &QThread::finished, thread, [] { --reels; }, Qt::DirectConnection);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    ++reels;
    thread->start(QThread::HighPriority);
}
void ReelSource::open(const QString &path) { QMetaObject::invokeMethod(reel, [r = reel, path] { r->open(path); }, Qt::QueuedConnection); }
void ReelSource::setPart(const Part &p) { if (reel) QMetaObject::invokeMethod(reel, [r = reel, p] { r->setPart(p); }, Qt::QueuedConnection); }
void ReelSource::seek(double t, bool anew)
{
    if (!reel) return;
    reel->ask(t); reel->atEnd = false;
    QMetaObject::invokeMethod(reel, [r = reel, t, anew] { r->seek(t, anew); }, Qt::QueuedConnection);
}
void ReelSource::run(bool on) { if (reel) QMetaObject::invokeMethod(reel, [r = reel, on] { r->run(on); }, Qt::QueuedConnection); }
double ReelSource::position() const { return reel ? reel->position() : 0; }
int ReelSource::turns() const { return reel ? reel->turns.load() : 0; }
bool ReelSource::isAtEnd() const { return reel && reel->atEnd; }
void ReelSource::setGain(double g) { if (reel) reel->setGain(g); }
void ReelSource::fade(std::optional<double> from, double to, double seconds) { if (reel) reel->fade(from, to, seconds); }
double ReelSource::level() const { return reel ? reel->level() : 1; }
void ReelSource::setDevice(const QByteArray &id) { if (reel) reel->setDevice(id); }
void ReelSource::close()
{
    if (!reel) return;
    { std::lock_guard l(link->m); link->owner = nullptr; }
    QMetaObject::invokeMethod(reel, [r = reel, t = thread] { r->close(); t->quit(); }, Qt::QueuedConnection);
    reel = nullptr; thread = nullptr;
}
void ReelSource::finishAll() { for (int i = 0; i < 300 && reels > 0; ++i) QThread::msleep(10); }
int ReelSource::players() { return decks; }

} // namespace amvon
